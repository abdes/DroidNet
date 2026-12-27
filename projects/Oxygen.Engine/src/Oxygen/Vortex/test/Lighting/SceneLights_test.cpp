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
#include <Oxygen/Core/Types/Frame.h>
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
#include <Oxygen/Vortex/test/Fixtures/SceneLightsTest.h>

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
    std::function<bool(SceneNode& lamp)> apply;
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

  //! Those that both kinds of lamp take.
  template <typename Lamp> auto CommonEdits() -> std::vector<Edit>
  {
    using Record = ForwardLocalLightRecord;
    return {
      {
        .name = "Place",
        .apply = [](SceneNode& lamp) -> bool {
          return lamp.GetTransform().SetLocalPosition({ 7.0F, 8.0F, 9.0F });
        },
        .is_there = [](const LocalLight& light, const Record& record) -> bool {
          constexpr auto kPlace = glm::vec3 { 7.0F, 8.0F, 9.0F };
          return light.position == kPlace && record.position_ws == kPlace;
        },
      },
      {
        .name = "Range",
        .apply = [](SceneNode& lamp) -> bool {
          return lamp.GetLight<Lamp>().SetRange(4.0F);
        },
        .is_there = [](const LocalLight& light, const Record& record) -> bool {
          return light.range == 4.0F && record.range_m == 4.0F
            && record.inverse_range_m == 0.25F;
        },
      },
      {
        .name = "Color",
        .apply = [](SceneNode& lamp) -> bool {
          return lamp.GetLight<Lamp>().SetColor({ 1.0F, 0.0F, 0.0F });
        },
        .is_there = [](const LocalLight& light, const Record& record) -> bool {
          return light.color == glm::vec3 { 1.0F, 0.0F, 0.0F }
          && record.intensity_rgb_cd.r > 0.0F
            && record.intensity_rgb_cd.g == 0.0F;
        },
      },
      {
        .name = "Flux",
        .apply = [](SceneNode& lamp) -> bool {
          return lamp.GetLight<Lamp>().SetLuminousFluxLm(0.0F);
        },
        .is_there = [](const LocalLight& light, const Record& record) -> bool {
          return light.luminous_flux_lm == 0.0F
            && record.intensity_rgb_cd == glm::vec3 { 0.0F };
        },
      },
      {
        .name = "Exposure",
        .apply = [](SceneNode& lamp) -> bool {
          return lamp.GetLight<Lamp>().SetExposureCompensationEv(2.0F);
        },
        .is_there = [](const LocalLight& light, const Record&) -> bool {
          return light.exposure_compensation_ev == 2.0F;
        },
      },
      {
        .name = "SourceRadius",
        .apply = [](SceneNode& lamp) -> bool {
          return lamp.GetLight<Lamp>().SetSourceRadius(0.5F);
        },
        .is_there = [](const LocalLight& light, const Record& record) -> bool {
          return light.source_radius == 0.5F && record.source_radius_m == 0.5F;
        },
      },
      {
        .name = "CastsShadows",
        .apply = [](SceneNode& lamp) -> bool {
          return lamp.GetLight<Lamp>().SetCastsShadows(true);
        },
        .is_there = [](const LocalLight& light, const Record& record) -> bool {
          return light.flags == kLocalLightFlagCastsShadows
            && record.flags == light.flags;
        },
      },
      {
        .name = "Shadow",
        .apply = [](SceneNode& lamp) -> bool {
          return lamp.GetLight<Lamp>().SetShadow({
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
      .apply = [](SceneNode& lamp) -> bool {
        return lamp.GetLight<SpotLight>().SetConeAnglesRadians(0.1F, 0.2F);
      },
      .is_there = [](const LocalLight& light, const Record& record) -> bool {
        return light.inner_cone_half_angle_radians == 0.1F
          && light.outer_cone_half_angle_radians == 0.2F
          && record.outer_cone_cosine > 0.98F;
      },
    });
    edits.push_back({
      .name = "Direction",
      .apply = [](SceneNode& lamp) -> bool {
        return lamp.GetTransform().SetLocalRotation(glm::angleAxis(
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

  class LightEditTest : public SceneLightsTest,
                        public ::testing::WithParamInterface<Edit> {
  protected:
    //! In the same frame, only the row of this lamp is sent.
    auto CheckEdit(SceneNode lamp) -> void
    {
      ASSERT_TRUE(LightNextFrame());
      const auto index = IndexOf(lamp);
      ASSERT_FALSE(GetParam().is_there(LightOf(lamp), RecordOf(lamp)));

      EXPECT_TRUE(GetParam().apply(lamp));
      ASSERT_TRUE(LightNextFrame());
      EXPECT_TRUE(GetParam().is_there(LightOf(lamp), RecordOf(lamp)));
      EXPECT_EQ(IndexOf(lamp), index);
      EXPECT_EQ(WrittenRecords(), 1U);
      EXPECT_EQ(WrittenEntries(), 0U);
    }
  };

  class PointEditTest : public LightEditTest { };
  NOLINT_TEST_P(PointEditTest, RowHasTheNewValueInTheSameFrame)
  {
    Lamps().AddPoint();
    CheckEdit(Lamps().AddPoint());
  }
  INSTANTIATE_TEST_SUITE_P(Properties, PointEditTest,
    ::testing::ValuesIn(CommonEdits<PointLight>()), NameOf);

  class SpotEditTest : public LightEditTest { };
  NOLINT_TEST_P(SpotEditTest, RowHasTheNewValueInTheSameFrame)
  {
    Lamps().AddSpot();
    CheckEdit(Lamps().AddSpot());
  }
  INSTANTIATE_TEST_SUITE_P(
    Properties, SpotEditTest, ::testing::ValuesIn(SpotEdits()), NameOf);

  NOLINT_TEST_F(SceneLightsTest, LampThatFollowsItsParentIsMadeAnew)
  {
    auto post = Lamps().Get().CreateNode("Post");
    auto lamp = Lamps().Get().CreateChildNode(post, "Lamp");
    ASSERT_HAS_VALUE(lamp);
    ASSERT_TRUE(lamp->GetLight<SpotLight>().Attach());
    ASSERT_TRUE(LightNextFrame());

    const auto turn
      = glm::angleAxis(glm::half_pi<float>(), glm::vec3 { 0.0F, 0.0F, 1.0F });
    ASSERT_TRUE(post.GetTransform().SetLocalPosition({ 1.0F, 2.0F, 3.0F }));
    ASSERT_TRUE(post.GetTransform().SetLocalRotation(turn));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(LightOf(*lamp).position, (glm::vec3 { 1.0F, 2.0F, 3.0F }));
    EXPECT_LT(
      glm::distance(LightOf(*lamp).direction, turn * space::node::Forward),
      1.0e-5F);
    EXPECT_EQ(WrittenRecords(), 1U);
  }

  NOLINT_TEST_F(SceneLightsTest, PointThatBecomesASpotKeepsItsRow)
  {
    auto lamp = Lamps().AddPoint();
    ASSERT_TRUE(LightNextFrame());
    const auto index = IndexOf(lamp);

    ASSERT_TRUE(lamp.DetachLight());
    ASSERT_TRUE(lamp.GetLight<SpotLight>().Attach());
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(LightOf(lamp).kind, LocalLightKind::kSpot);
    EXPECT_EQ(RecordOf(lamp).kind, 1U);
    EXPECT_EQ(IndexOf(lamp), index);
  }

  //=== Only what changed
  //===--------------------------------------------------//

  NOLINT_TEST_F(SceneLightsTest, OneOfAThousandLampsIsSentAlone)
  {
    constexpr auto kCount = 1000U;
    auto lamps = std::vector<SceneNode> {};
    for (auto i = 0U; i < kCount; ++i) {
      lamps.push_back(i % 2U == 0U ? Lamps().AddPoint() : Lamps().AddSpot());
    }
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(WrittenRecords(), kCount);
    EXPECT_EQ(WrittenEntries(), kCount);
    const auto sent = Kept().GetStats().sent_bytes;

    Gfx().command_lists_.clear();
    ASSERT_TRUE(LightNextFrame());
    EXPECT_TRUE(Gfx().command_lists_.empty());
    EXPECT_TRUE(Kept().ChangedLights().empty());

    ASSERT_TRUE(
      lamps.at(500U).GetTransform().SetLocalPosition({ 1.0F, 0.0F, 0.0F }));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(WrittenRecords(), 1U);
    EXPECT_EQ(WrittenEntries(), 0U);
    EXPECT_EQ(
      Kept().GetStats().sent_bytes, sent + sizeof(ForwardLocalLightRecord));
  }

  NOLINT_TEST_F(SceneLightsTest, ChangedLightsSayWhereTheyWereBefore)
  {
    auto lamp = Lamps().AddPoint({ .range = 5.0F }, { 1.0F, 2.0F, 3.0F });
    ASSERT_TRUE(LightNextFrame());
    ASSERT_EQ(Kept().ChangedLights().size(), 1U);
    EXPECT_EQ(Kept().ChangedLights().front().index, IndexOf(lamp));
    EXPECT_EQ(Kept().ChangedLights().front().sphere_before, std::nullopt);

    ASSERT_TRUE(lamp.GetTransform().SetLocalPosition({ 9.0F, 0.0F, 0.0F }));
    ASSERT_TRUE(LightNextFrame());
    ASSERT_EQ(Kept().ChangedLights().size(), 1U);
    EXPECT_EQ(Kept().ChangedLights().front().sphere_before,
      (glm::vec4 { 1.0F, 2.0F, 3.0F, 5.0F }));

    const auto index = IndexOf(lamp);
    ASSERT_TRUE(Lamps().Get().DestroyNode(lamp));
    ASSERT_TRUE(LightNextFrame());
    ASSERT_EQ(Kept().ChangedLights().size(), 1U);
    EXPECT_EQ(Kept().ChangedLights().front().index, index);
    EXPECT_EQ(Kept().ChangedLights().front().sphere_before,
      (glm::vec4 { 9.0F, 0.0F, 0.0F, 5.0F }));
  }

  NOLINT_TEST_F(SceneLightsTest, LostJobIsSentAgain)
  {
    auto lamp = Lamps().AddPoint({ .range = 5.0F });
    ASSERT_TRUE(LightNextFrame());
    ASSERT_TRUE(lamp.GetTransform().SetLocalPosition({ 9.0F, 0.0F, 0.0F }));
    Lamps().AddPoint();
    Gfx().SetFailSubmission(true);
    EXPECT_FALSE(LightNextFrame());
    Gfx().SetFailSubmission(false);
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(WrittenRecords(), 2U);
    EXPECT_EQ(WrittenEntries(), 1U);

    // The place that the lamp had before the failure is not lost.
    const auto& changed = Kept().ChangedLights();
    ASSERT_EQ(changed.size(), 2U);
    EXPECT_EQ(
      changed.front().sphere_before, (glm::vec4 { 0.0F, 0.0F, 0.0F, 5.0F }));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_TRUE(Kept().ChangedLights().empty());
  }

  //=== On and off
  //===---------------------------------------------------------//

  NOLINT_TEST_F(SceneLightsTest, LampThatIsSwitchedOffLeavesTheListAtOnce)
  {
    auto first = Lamps().AddPoint();
    auto lamp = Lamps().AddPoint();
    ASSERT_TRUE(LightNextFrame());
    const auto index = IndexOf(lamp);
    ASSERT_HAS_VALUE(index);

    ASSERT_TRUE(lamp.GetLight<PointLight>().SetAffectsWorld(false));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(IndexOf(lamp), std::nullopt);
    EXPECT_TRUE(IndexOf(first).has_value());

    ASSERT_TRUE(lamp.GetLight<PointLight>().SetAffectsWorld(true));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(IndexOf(lamp), index);
    EXPECT_EQ(WrittenEntries(), 1U);
  }

  NOLINT_TEST_F(SceneLightsTest, LampThatIsHiddenWithItsParentLeavesTheList)
  {
    auto room = Lamps().Get().CreateNode("Room");
    auto lamp = Lamps().Get().CreateChildNode(room, "Lamp");
    ASSERT_HAS_VALUE(lamp);
    ASSERT_TRUE(lamp->GetLight<PointLight>().Attach());
    ASSERT_TRUE(LightNextFrame());
    const auto index = IndexOf(*lamp);
    ASSERT_HAS_VALUE(index);

    SetVisible(room, false);
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(IndexOf(*lamp), std::nullopt);

    SetVisible(room, true);
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(IndexOf(*lamp), index);
  }

  NOLINT_TEST_F(SceneLightsTest, LampThatReachesNothingIsNotActive)
  {
    auto lamp = Lamps().AddPoint({ .range = 0.0F });
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(IndexOf(lamp), std::nullopt);

    ASSERT_TRUE(lamp.GetLight<PointLight>().SetRange(2.0F));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_TRUE(IndexOf(lamp).has_value());
  }

  //! What is changed while it is off is there when it is on again.
  NOLINT_TEST_F(SceneLightsTest, LampThatWasOffHasItsNewValues)
  {
    auto lamp = Lamps().AddPoint();
    ASSERT_TRUE(LightNextFrame());
    SetVisible(lamp, false);
    ASSERT_TRUE(LightNextFrame());
    ASSERT_TRUE(lamp.GetLight<PointLight>().SetRange(3.0F));
    ASSERT_TRUE(LightNextFrame());
    SetVisible(lamp, true);
    ASSERT_TRUE(LightNextFrame());
    EXPECT_EQ(RecordOf(lamp).range_m, 3.0F);
  }

  //=== Lamps without a usable value
  //===---------------------------------------//

  NOLINT_TEST_F(SceneLightsTest, LampWhosePlaceIsNoNumberIsNamed)
  {
    Lamps().AddPoint();
    auto lost = Lamps().AddPointOutOfNumbers();
    ASSERT_TRUE(LightNextFrame());
    const auto failure = Kept().FindFailure();
    ASSERT_HAS_VALUE(failure);
    EXPECT_EQ(failure->error, LightingPreparationError::kInvalidInput);
    EXPECT_EQ(failure->family, LightingSelectionFamily::kLocal);
    EXPECT_EQ(failure->light_name, "Lost lamp");
    EXPECT_EQ(failure->light_index, IndexOf(lost));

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

  NOLINT_TEST_F(SceneLightsTest, LampThatIsDestroyedFailsNobody)
  {
    auto lost = Lamps().AddPointOutOfNumbers();
    ASSERT_TRUE(LightNextFrame());
    ASSERT_TRUE(Kept().FindFailure().has_value());
    ASSERT_TRUE(Lamps().Get().DestroyNode(lost));
    ASSERT_TRUE(LightNextFrame());
    EXPECT_FALSE(Kept().FindFailure().has_value());
  }

  //=== Scenes
  //===-------------------------------------------------------------//

  NOLINT_TEST_F(SceneLightsTest, ScenesInTurnsMakeNothingAgain)
  {
    auto scenes = std::array<LitScene, 2U> {};
    auto kept = std::array { KeeperOf(scenes.at(0)), KeeperOf(scenes.at(1)) };
    auto number = 0U;
    const auto light = [&](const std::size_t which) -> void {
      kept.at(which)->Prepare(frame::SequenceNumber { ++number });
      EXPECT_TRUE(Send(*kept.at(which)));
    };
    for (auto& lamps : scenes) {
      lamps.AddPoint();
      lamps.AddSpot();
      lamps.Get().Update();
    }
    light(0U);
    light(1U);
    Gfx().command_lists_.clear();
    for (const auto which : { 0U, 1U, 0U, 1U }) {
      light(which);
      EXPECT_TRUE(kept.at(which)->ChangedLights().empty());
      EXPECT_EQ(kept.at(which)->GetStats().added, 2U);
    }
    EXPECT_TRUE(Gfx().command_lists_.empty());
  }

  NOLINT_TEST_F(SceneLightsTest, SceneThatEndsIsNotKeptAlive)
  {
    auto scene = std::optional<LitScene> { std::in_place };
    scene->AddPoint();
    scene->Get().Update();
    const auto kept = KeeperOf(*scene);
    kept->Prepare(frame::SequenceNumber { 1U });
    EXPECT_NE(kept->GetScene(), nullptr);
    scene.reset();
    EXPECT_EQ(kept->GetScene(), nullptr);
  }

} // namespace
} // namespace oxygen::vortex::testing
