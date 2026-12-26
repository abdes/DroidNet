//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <string_view>

#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scene::testing {

//! A value out of its range is refused, and the error names it.
NOLINT_TEST(EnvironmentComponentsTest, LocalFogVolumeRefusesValuesOutOfRange)
{
  using environment::LocalFogVolumeSettings;
  struct Case {
    std::string_view field;
    LocalFogVolumeSettings settings;
  };
  const auto cases = std::to_array<Case>({
    {
      .field = "radial_fog_extinction",
      .settings = { .radial_fog_extinction = -1.0F },
    },
    {
      .field = "height_fog_extinction",
      .settings = { .height_fog_extinction = -2.0F },
    },
    {
      .field = "height_fog_falloff",
      .settings = { .height_fog_falloff = -3.0F },
    },
    { .field = "fog_phase_g", .settings = { .fog_phase_g = 2.0F } },
    { .field = "fog_phase_g", .settings = { .fog_phase_g = -0.25F } },
    {
      .field = "fog_albedo",
      .settings = { .fog_albedo = { -0.5F, 0.5F, 0.5F } },
    },
    {
      .field = "fog_albedo",
      .settings = { .fog_albedo = { 0.5F, 0.5F, 1.5F } },
    },
    {
      .field = "fog_emissive",
      .settings = { .fog_emissive = { -1.0F, 2.0F, 3.0F } },
    },
    { .field = "sort_priority", .settings = { .sort_priority = 500 } },
    { .field = "sort_priority", .settings = { .sort_priority = -500 } },
  });

  for (const auto& [field, settings] : cases) {
    SCOPED_TRACE(field);
    const auto error = ValidateSettings(settings);
    ASSERT_HAS_VALUE(error);
    EXPECT_EQ(error->field, field);
  }
  EXPECT_FALSE(ValidateSettings(LocalFogVolumeSettings {
                                  .height_fog_offset = -1.25F,
                                  .fog_emissive = { 0.0F, 2.0F, 3.0F },
                                })
      .has_value());
}

NOLINT_TEST(EnvironmentComponentsTest,
  DirectionalLightExposesExplicitAtmosphereLightAuthoring)
{
  const auto light = DirectionalLight { DirectionalLightSettings {
    .atmosphere_light_slot = AtmosphereLightSlot::kSecondary,
    .use_per_pixel_atmosphere_transmittance = true,
    .atmosphere_disk_luminance_scale = { 1.2F, 0.9F, 0.8F },
  } };

  EXPECT_EQ(light.GetAtmosphereLightSlot(), AtmosphereLightSlot::kSecondary);
  EXPECT_TRUE(light.GetUsePerPixelAtmosphereTransmittance());
  EXPECT_EQ(light.GetAtmosphereDiskLuminanceScale(), Vec3(1.2F, 0.9F, 0.8F));
}

} // namespace oxygen::scene::testing
