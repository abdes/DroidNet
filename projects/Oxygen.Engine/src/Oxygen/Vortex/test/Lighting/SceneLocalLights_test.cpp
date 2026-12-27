//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Lighting/Types/ForwardLocalLightRecord.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Types/LightFlags.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fixtures/LitScene.h>
#include <Oxygen/Vortex/test/Fixtures/SceneLocalLightsTest.h>

namespace oxygen::vortex::testing {
namespace {

  using scene::PointLight;
  using scene::SceneNode;
  using scene::SceneNodeFlags;
  using scene::SpotLight;

  auto SetVisible(SceneNode& node, const bool visible) -> void
  {
    EXPECT_TRUE(
      node.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, visible));
  }

  //=== Edits
  //===--------------------------------------------------------------//

  struct Edit {
    std::string name;
    std::function<bool(SceneNode& light)> apply;
    //! Whether it is what the CPU and the GPU have.
    std::function<bool(const LocalLight&, const ForwardLocalLightRecord&)>
      is_there;
  };

  auto PrintTo(const Edit& edit, std::ostream* const out) -> void
  {
    *out << edit.name;
  }

  auto NameOf(const ::testing::TestParamInfo<Edit>& info) -> std::string
  {
    return info.param.name;
  }

  //! Those that both kinds of light take.
  template <typename LightType> auto CommonEdits() -> std::vector<Edit>
  {
    using Record = ForwardLocalLightRecord;
    return {
      {
        .name = "Place",
        .apply = [](SceneNode& light) -> bool {
          return light.GetTransform().SetLocalPosition({ 7.0F, 8.0F, 9.0F });
        },
        .is_there = [](const LocalLight& light, const Record& record) -> bool {
          constexpr auto kPlace = glm::vec3 { 7.0F, 8.0F, 9.0F };
          return light.position == kPlace && record.position_ws == kPlace;
        },
      },
      {
        .name = "Range",
        .apply = [](SceneNode& light) -> bool {
          return light.GetLight<LightType>().SetRange(4.0F);
        },
        .is_there = [](const LocalLight& light, const Record& record) -> bool {
          return light.range == 4.0F && record.range_m == 4.0F
            && record.inverse_range_m == 0.25F;
        },
      },
      {
        .name = "Color",
        .apply = [](SceneNode& light) -> bool {
          return light.GetLight<LightType>().SetColor({ 1.0F, 0.0F, 0.0F });
        },
        .is_there = [](const LocalLight& light, const Record& record) -> bool {
          return light.color == glm::vec3 { 1.0F, 0.0F, 0.0F }
          && record.intensity_rgb_cd.r > 0.0F
            && record.intensity_rgb_cd.g == 0.0F;
        },
      },
      {
        .name = "Flux",
        .apply = [](SceneNode& light) -> bool {
          return light.GetLight<LightType>().SetLuminousFluxLm(0.0F);
        },
        .is_there = [](const LocalLight& light, const Record& record) -> bool {
          return light.luminous_flux_lm == 0.0F
            && record.intensity_rgb_cd == glm::vec3 { 0.0F };
        },
      },
      {
        .name = "Exposure",
        .apply = [](SceneNode& light) -> bool {
          return light.GetLight<LightType>().SetExposureCompensationEv(2.0F);
        },
        .is_there = [](const LocalLight& light, const Record&) -> bool {
          return light.exposure_compensation_ev == 2.0F;
        },
      },
      {
        .name = "SourceRadius",
        .apply = [](SceneNode& light) -> bool {
          return light.GetLight<LightType>().SetSourceRadius(0.5F);
        },
        .is_there = [](const LocalLight& light, const Record& record) -> bool {
          return light.source_radius == 0.5F && record.source_radius_m == 0.5F;
        },
      },
      {
        .name = "CastsShadows",
        .apply = [](SceneNode& light) -> bool {
          return light.GetLight<LightType>().SetCastsShadows(true);
        },
        .is_there = [](const LocalLight& light, const Record& record) -> bool {
          return light.flags == kLocalLightFlagCastsShadows
            && record.flags == light.flags;
        },
      },
      {
        .name = "Shadow",
        .apply = [](SceneNode& light) -> bool {
          return light.GetLight<LightType>().SetShadow({
            .bias = 0.25F,
            .normal_bias = 0.5F,
            .contact_shadows = true,
            .resolution_hint = scene::ShadowResolutionHint::kUltra,
          });
        },
        .is_there = [](const LocalLight& light, const Record& record) -> bool {
          return light.shadow_bias == 0.25F && light.shadow_normal_bias == 0.5F
            && light.shadow_resolution_hint
            == scene::ShadowResolutionHint::kUltra
            && light.flags == kLightFlagContactShadows
            && record.flags == light.flags;
        },
      },
    };
  }

  auto SpotEdits() -> std::vector<Edit>
  {
    using Record = ForwardLocalLightRecord;
    auto edits = CommonEdits<SpotLight>();
    edits.push_back({
      .name = "Cone",
      .apply = [](SceneNode& light) -> bool {
        return light.GetLight<SpotLight>().SetConeAnglesRadians(0.1F, 0.2F);
      },
      .is_there = [](const LocalLight& light, const Record& record) -> bool {
        return light.inner_cone_half_angle_radians == 0.1F
          && light.outer_cone_half_angle_radians == 0.2F
          && record.outer_cone_cosine > 0.98F;
      },
    });
    edits.push_back({
      .name = "Direction",
      .apply = [](SceneNode& light) -> bool {
        return light.GetTransform().SetLocalRotation(glm::angleAxis(
          glm::half_pi<float>(), glm::vec3 { 1.0F, 0.0F, 0.0F }));
      },
      .is_there = [](const LocalLight& light, const Record& record) -> bool {
        const auto expected = glm::angleAxis(glm::half_pi<float>(),
                                glm::vec3 { 1.0F, 0.0F, 0.0F })
          * space::node::Forward;
        return glm::distance(light.direction, expected) < 1.0e-5F
          && glm::distance(record.emitted_direction_ws, expected) < 1.0e-5F;
      },
    });
    return edits;
  }

  class LightEditTest : public SceneLocalLightsTest,
                        public ::testing::WithParamInterface<Edit> {
  protected:
    //! In the same frame, only the row of this local light is sent.
    auto CheckEdit(SceneNode light) -> void
    {
      ASSERT_TRUE(LightNextFrame());
      const auto index = IndexOf(light);
      ASSERT_FALSE(GetParam().is_there(LightOf(light), RecordOf(light)));

      EXPECT_TRUE(GetParam().apply(light));
      ASSERT_TRUE(LightNextFrame());
      EXPECT_TRUE(GetParam().is_there(LightOf(light), RecordOf(light)));
      EXPECT_EQ(IndexOf(light), index);
      EXPECT_EQ(WrittenRecords(), 1U);
      EXPECT_EQ(WrittenEntries(), 0U);
    }
  };

  class PointEditTest : public LightEditTest { };
  NOLINT_TEST_P(PointEditTest, RowHasTheNewValueInTheSameFrame)
  {
    Scene().AddPoint();
    CheckEdit(Scene().AddPoint());
  }
  INSTANTIATE_TEST_SUITE_P(Properties, PointEditTest,
    ::testing::ValuesIn(CommonEdits<PointLight>()), NameOf);

  class SpotEditTest : public LightEditTest { };
  NOLINT_TEST_P(SpotEditTest, RowHasTheNewValueInTheSameFrame)
  {
    Scene().AddSpot();
    CheckEdit(Scene().AddSpot());
  }
  INSTANTIATE_TEST_SUITE_P(
    Properties, SpotEditTest, ::testing::ValuesIn(SpotEdits()), NameOf);

  NOLINT_TEST_F(SceneLocalLightsTest, LightThatFollowsItsParentIsMadeAnew)
  {
    auto post = Scene().Get().CreateNode("Post");
    auto light = Scene().Get().CreateChildNode(post, "Local light");
    ASSERT_HAS_VALUE(light);
    ASSERT_TRUE(light->GetLight<SpotLight>().Attach());
    ASSERT_TRUE(LightNextFrame());

    const auto turn
      = glm::angleAxis(glm::half_pi<float>(), glm::vec3 { 0.0F, 0.0F, 1.0F });
    ASSERT_TRUE(post.GetTransform().SetLocalPosition({ 1.0F, 2.0F, 3.0F }));
    ASSERT_TRUE(post.GetTransform().SetLocalRotation(turn));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(LightOf(*light).position, (glm::vec3 { 1.0F, 2.0F, 3.0F }));
    EXPECT_LT(
      glm::distance(LightOf(*light).direction, turn * space::node::Forward),
      1.0e-5F);
    EXPECT_EQ(WrittenRecords(), 1U);
  }

  NOLINT_TEST_F(SceneLocalLightsTest, PointThatBecomesASpotKeepsItsRow)
  {
    auto light = Scene().AddPoint();
    ASSERT_TRUE(LightNextFrame());
    const auto index = IndexOf(light);

    ASSERT_TRUE(light.DetachLight());
    ASSERT_TRUE(light.GetLight<SpotLight>().Attach());
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(LightOf(light).kind, LocalLightKind::kSpot);
    EXPECT_EQ(RecordOf(light).kind, 1U);
    EXPECT_EQ(IndexOf(light), index);
  }

  //=== Only what changed
  //===--------------------------------------------------//

  NOLINT_TEST_F(SceneLocalLightsTest, OneOfAThousandLightsIsSentAlone)
  {
    constexpr auto kCount = 1000U;
    auto lights = std::vector<SceneNode> {};
    for (auto i = 0U; i < kCount; ++i) {
      lights.push_back(i % 2U == 0U ? Scene().AddPoint() : Scene().AddSpot());
    }
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(WrittenRecords(), kCount);
    EXPECT_EQ(WrittenEntries(), kCount);
    const auto sent = Kept().GetStats().sent_bytes;

    Gfx().command_lists_.clear();
    ASSERT_TRUE(LightNextFrame());
    EXPECT_TRUE(Gfx().command_lists_.empty());

    ASSERT_TRUE(
      lights.at(500U).GetTransform().SetLocalPosition({ 1.0F, 0.0F, 0.0F }));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(WrittenRecords(), 1U);
    EXPECT_EQ(WrittenEntries(), 0U);
    EXPECT_EQ(
      Kept().GetStats().sent_bytes, sent + sizeof(ForwardLocalLightRecord));
  }

  NOLINT_TEST_F(SceneLocalLightsTest, LostJobIsSentAgain)
  {
    auto light = Scene().AddPoint({ .range = 5.0F });
    ASSERT_TRUE(LightNextFrame());
    ASSERT_TRUE(light.GetTransform().SetLocalPosition({ 9.0F, 0.0F, 0.0F }));
    Scene().AddPoint();
    Gfx().SetFailSubmission(true);
    EXPECT_FALSE(LightNextFrame());
    Gfx().SetFailSubmission(false);
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(WrittenRecords(), 2U);
    EXPECT_EQ(WrittenEntries(), 1U);
  }

  //=== On and off
  //===---------------------------------------------------------//

  NOLINT_TEST_F(SceneLocalLightsTest, LightThatIsSwitchedOffLeavesTheListAtOnce)
  {
    auto first = Scene().AddPoint();
    auto light = Scene().AddPoint();
    ASSERT_TRUE(LightNextFrame());
    const auto index = IndexOf(light);
    ASSERT_HAS_VALUE(index);

    ASSERT_TRUE(light.GetLight<PointLight>().SetAffectsWorld(false));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(IndexOf(light), std::nullopt);
    EXPECT_TRUE(IndexOf(first).has_value());

    ASSERT_TRUE(light.GetLight<PointLight>().SetAffectsWorld(true));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(IndexOf(light), index);
    EXPECT_EQ(WrittenEntries(), 1U);
  }

  NOLINT_TEST_F(
    SceneLocalLightsTest, LightThatIsHiddenWithItsParentLeavesTheList)
  {
    auto room = Scene().Get().CreateNode("Room");
    auto light = Scene().Get().CreateChildNode(room, "Local light");
    ASSERT_HAS_VALUE(light);
    ASSERT_TRUE(light->GetLight<PointLight>().Attach());
    ASSERT_TRUE(LightNextFrame());
    const auto index = IndexOf(*light);
    ASSERT_HAS_VALUE(index);

    SetVisible(room, false);
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(IndexOf(*light), std::nullopt);

    SetVisible(room, true);
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(IndexOf(*light), index);
  }

  NOLINT_TEST_F(SceneLocalLightsTest, LightThatReachesNothingIsNotActive)
  {
    auto light = Scene().AddPoint({ .range = 0.0F });
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(IndexOf(light), std::nullopt);

    ASSERT_TRUE(light.GetLight<PointLight>().SetRange(2.0F));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_TRUE(IndexOf(light).has_value());
  }

  //! What is changed while it is off is there when it is on again.
  NOLINT_TEST_F(SceneLocalLightsTest, LightThatWasOffHasItsNewValues)
  {
    auto light = Scene().AddPoint();
    ASSERT_TRUE(LightNextFrame());
    SetVisible(light, false);
    ASSERT_TRUE(LightNextFrame());
    ASSERT_TRUE(light.GetLight<PointLight>().SetRange(3.0F));
    ASSERT_TRUE(LightNextFrame());
    SetVisible(light, true);
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(RecordOf(light).range_m, 3.0F);
  }

  //=== Local lights without a usable value
  //===---------------------------------------//

  NOLINT_TEST_F(SceneLocalLightsTest, LightWhosePlaceIsNoNumberIsNamed)
  {
    Scene().AddPoint();
    auto lost = Scene().AddPointOutOfNumbers();
    ASSERT_TRUE(LightNextFrame());
    const auto failure = Kept().FindFailure();
    ASSERT_HAS_VALUE(failure);
    EXPECT_EQ(failure->error, LightingPreparationError::kInvalidInput);
    EXPECT_EQ(failure->family, LightingSelectionFamily::kLocal);
    EXPECT_EQ(failure->light_name, "Lost local light");
    EXPECT_EQ(failure->local_light_index, IndexOf(lost));

    SetVisible(lost, false);
    ASSERT_TRUE(LightNextFrame());
    EXPECT_FALSE(Kept().FindFailure().has_value()) << "it does not shine";

    SetVisible(lost, true);
    ASSERT_TRUE(LightNextFrame());
    EXPECT_TRUE(Kept().FindFailure().has_value());

    ASSERT_TRUE(lost.GetTransform().SetLocalPosition(glm::vec3 { 0.0F }));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_FALSE(Kept().FindFailure().has_value());
  }

  NOLINT_TEST_F(SceneLocalLightsTest, LightThatIsDestroyedFailsNobody)
  {
    auto lost = Scene().AddPointOutOfNumbers();
    ASSERT_TRUE(LightNextFrame());
    ASSERT_TRUE(Kept().FindFailure().has_value());
    ASSERT_TRUE(Scene().Get().DestroyNode(lost));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_FALSE(Kept().FindFailure().has_value());
  }

  //=== Scenes
  //===-------------------------------------------------------------//

  NOLINT_TEST_F(SceneLocalLightsTest, ScenesInTurnsMakeNothingAgain)
  {
    auto scenes = std::array<LitScene, 2U> {};
    auto kept = std::array { KeeperOf(scenes.at(0)), KeeperOf(scenes.at(1)) };
    const auto light = [&](const std::size_t which) -> void {
      kept.at(which)->Prepare();
      EXPECT_TRUE(Send(*kept.at(which)));
    };
    for (auto& scene : scenes) {
      scene.AddPoint();
      scene.AddSpot();
      scene.Get().Update();
    }
    light(0U);
    light(1U);
    Gfx().command_lists_.clear();
    for (const auto which : { 0U, 1U, 0U, 1U }) {
      light(which);
      EXPECT_EQ(kept.at(which)->GetStats().added, 2U);
    }
    EXPECT_TRUE(Gfx().command_lists_.empty());
  }

  NOLINT_TEST_F(SceneLocalLightsTest, SceneThatEndsIsNotKeptAlive)
  {
    auto scene = std::optional<LitScene> { std::in_place };
    scene->AddPoint();
    scene->Get().Update();
    const auto kept = KeeperOf(*scene);
    kept->Prepare();
    EXPECT_NE(kept->GetScene(), nullptr);
    scene.reset();
    EXPECT_EQ(kept->GetScene(), nullptr);
  }

} // namespace
} // namespace oxygen::vortex::testing
