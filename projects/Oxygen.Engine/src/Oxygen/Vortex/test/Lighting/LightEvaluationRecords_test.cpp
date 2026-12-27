//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>

#include <glm/ext/vector_float3.hpp>

#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Lighting/Internal/LightEvaluationRecords.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightFlags.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

namespace oxygen::vortex::lighting::internal {
namespace {

  NOLINT_TEST(
    LightEvaluationRecordsTest, ResolvesUnitsModifiersAndStableSelectionIndices)
  {
    auto input = FrameLightSelection {};
    input.directional_lights = {
      FrameDirectionalLightSelection {
        .source_node = {},
        .direction = { 0.0F, -4.0F, 0.0F },
        .color = { 0.25F, 0.5F, 1.0F },
        .illuminance_lux = 32.0F,
        .exposure_compensation_ev = 1.0F,
      },
    };
    const auto directionals = ResolveDirectionalLightRecords(input);
    const auto point = ResolveLocalLightRecord(
      { .range = 16.0F, .luminous_flux_lm = 1000.0F }, LocalLightIndex { 0U });
    const auto spot = ResolveLocalLightRecord(
      {
        .kind = LocalLightKind::kSpot,
        .position = { 1.0F, 2.0F, 3.0F },
        .range = 8.0F,
        .color = { 0.5F, 1.0F, 0.0F },
        .luminous_flux_lm = 2000.0F,
        .exposure_compensation_ev = -1.0F,
        .direction = { 0.0F, 0.0F, -4.0F },
        .inner_cone_half_angle_radians = 0.0F,
        .outer_cone_half_angle_radians = std::numbers::pi_v<float> / 2.0F,
        .source_radius = 0.125F,
        .flags = kLocalLightFlagCastsShadows | kLightFlagContactShadows,
      },
      LocalLightIndex { 7U });
    ASSERT_TRUE(directionals.has_value());
    ASSERT_TRUE(point.has_value());
    ASSERT_TRUE(spot.has_value());
    ASSERT_EQ(directionals->size(), 1U);
    const auto& directional = directionals->front();
    EXPECT_EQ(directional.direction_to_source_ws, (glm::vec3 { 0, -1, 0 }));
    EXPECT_EQ(directional.illuminance_rgb_lux, (glm::vec3 { 16, 32, 64 }));
    EXPECT_EQ(directional.selection_index, LightSelectionIndex { 0U });
    EXPECT_EQ(directional.reserved, (std::array<std::uint32_t, 3> {}));
    EXPECT_NEAR(
      point->intensity_rgb_cd.r, 1000.0 / (4.0 * std::numbers::pi), 1.0e-5);
    EXPECT_EQ(point->inverse_range_m, 0.0625F);
    EXPECT_EQ(spot->light_index, LocalLightIndex { 7U });
    EXPECT_EQ(spot->emitted_direction_ws, (glm::vec3 { 0, 0, -1 }));
    EXPECT_NEAR(spot->intensity_rgb_cd.g,
      1000.0 / (2.0 * std::numbers::pi / 3.0), 1.0e-4);
    EXPECT_EQ(spot->intensity_rgb_cd.r, spot->intensity_rgb_cd.g * 0.5F);
    EXPECT_EQ(spot->intensity_rgb_cd.b, 0.0F);
    EXPECT_EQ(spot->inverse_cone_cosine_width, 1.0F);
    EXPECT_EQ(spot->source_radius_m, 0.125F);
    EXPECT_EQ(spot->flags, 3U);
    EXPECT_EQ(spot->reserved, (std::array<std::uint32_t, 3> {}));
  }

  auto ErrorOf(const LocalLight& light)
    -> std::optional<LightingPreparationError>
  {
    const auto record = ResolveLocalLightRecord(light, LocalLightIndex { 0U });
    return record ? std::nullopt : std::optional { record.error() };
  }

  NOLINT_TEST(LightEvaluationRecordsTest, ConeThatFp32CannotHoldIsRejected)
  {
    constexpr float kInner = 4.0e-6F;
    constexpr float kOuter = 1.0e-5F;
    EXPECT_EQ(ErrorOf({
                .kind = LocalLightKind::kSpot,
                .range = 10.0F,
                .luminous_flux_lm = 100.0F,
                .direction = { 0.0F, 0.0F, -1.0F },
                .inner_cone_half_angle_radians = kInner,
                .outer_cone_half_angle_radians = kOuter,
              }),
      LightingPreparationError::kUnrepresentable);
  }

  NOLINT_TEST(LightEvaluationRecordsTest, NegativeFluxIsRejected)
  {
    EXPECT_EQ(ErrorOf({ .luminous_flux_lm = -1.0F }),
      LightingPreparationError::kInvalidInput);
  }

  NOLINT_TEST(
    LightEvaluationRecordsTest, ZeroRangeIsPreservedWithoutAnInfluenceFloor)
  {
    const auto record = ResolveLocalLightRecord(
      { .range = 0.0F, .luminous_flux_lm = 1000.0F, .source_radius = 0.5F },
      LocalLightIndex { 0U });
    ASSERT_TRUE(record.has_value());
    EXPECT_EQ(record->range_m, 0.0F);
    EXPECT_EQ(record->inverse_range_m, 0.0F);
    EXPECT_EQ(record->source_radius_m, 0.5F);
  }

  NOLINT_TEST(LightEvaluationRecordsTest, UnknownKindAndFlagsAreRejected)
  {
    EXPECT_EQ(ErrorOf({ .kind = static_cast<LocalLightKind>(255) }),
      LightingPreparationError::kInvalidInput);
    EXPECT_EQ(ErrorOf({ .flags = 0x80000000U }),
      LightingPreparationError::kInvalidInput);
  }

  NOLINT_TEST(
    LightEvaluationRecordsTest, InvalidDirectionAndReciprocalAreRejected)
  {
    EXPECT_EQ(ErrorOf({
                .kind = LocalLightKind::kSpot,
                .direction = glm::vec3 { 0.0F },
              }),
      LightingPreparationError::kInvalidInput);
    EXPECT_EQ(ErrorOf({ .range = std::numeric_limits<float>::denorm_min() }),
      LightingPreparationError::kUnrepresentable);
  }

  NOLINT_TEST(LightEvaluationRecordsTest,
    DirectionalArrayPreservesOrderAndAtmosphereSlots)
  {
    auto input = FrameLightSelection {};
    input.directional_lights = {
      FrameDirectionalLightSelection {
        .source_node = {},
        .illuminance_lux = 10.0F,
      },
      FrameDirectionalLightSelection {
        .source_node = {},
        .illuminance_lux = 20.0F,
        .exposure_compensation_ev = 1.0F,
        .atmosphere_light_slot = 1U,
      },
      FrameDirectionalLightSelection {
        .source_node = {},
        .illuminance_lux = 30.0F,
        .atmosphere_light_slot = 0U,
      },
    };
    const auto records = ResolveDirectionalLightRecords(input);
    ASSERT_TRUE(records.has_value());
    ASSERT_EQ(records->size(), 3U);
    EXPECT_EQ(records->at(0).selection_index, LightSelectionIndex { 0U });
    EXPECT_EQ(records->at(1).selection_index, LightSelectionIndex { 1U });
    EXPECT_EQ(records->at(2).selection_index, LightSelectionIndex { 2U });
    EXPECT_EQ(
      records->at(0).atmosphere_light_slot, kInvalidAtmosphereLightIndex);
    EXPECT_EQ(
      records->at(1).atmosphere_light_slot, AtmosphereLightIndex { 1U });
    EXPECT_EQ(
      records->at(2).atmosphere_light_slot, AtmosphereLightIndex { 0U });
    EXPECT_EQ(records->at(1).illuminance_rgb_lux, glm::vec3(40.0F));
  }

  NOLINT_TEST(LightEvaluationRecordsTest,
    DuplicateAtmosphereAssignmentRejectsTheWholeCandidate)
  {
    auto input = FrameLightSelection {};
    input.directional_lights = {
      FrameDirectionalLightSelection {
        .source_node = {},
        .atmosphere_light_slot = 1U,
      },
      FrameDirectionalLightSelection {
        .source_node = {},
        .atmosphere_light_slot = 1U,
      },
    };
    const auto records = ResolveDirectionalLightRecords(input);
    ASSERT_FALSE(records.has_value());
    EXPECT_EQ(records.error().family, LightingSelectionFamily::kDirectional);
    EXPECT_EQ(records.error().selection_index, LightSelectionIndex { 1U });
  }

} // namespace
} // namespace oxygen::vortex::lighting::internal
