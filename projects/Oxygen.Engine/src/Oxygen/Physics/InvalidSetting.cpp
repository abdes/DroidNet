//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <initializer_list>
#include <limits>
#include <numbers>
#include <optional>
#include <string_view>

#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Character/CharacterController.h>
#include <Oxygen/Physics/InvalidSetting.h>
#include <Oxygen/Physics/SimulationRange.h>
#include <Oxygen/Physics/SoftBody/SoftBodyDesc.h>

namespace oxygen::physics {

namespace {

  constexpr auto kLargestFloat = std::numeric_limits<float>::max();
  constexpr auto kSmallestScale = std::numeric_limits<float>::min();
  //! The part of its speed that a soft body loses in a second. It trembles with
  //! more.
  constexpr auto kLargestSoftBodyDamping = 10.0F;

  struct Setting final {
    std::string_view name;
    float value { 0.0F };
    float smallest { 0.0F };
    float largest { kLargestFloat };
  };

  auto FindOutside(const std::initializer_list<Setting> settings) noexcept
    -> std::optional<std::string_view>
  {
    for (const auto& setting : settings) {
      // What is not a number is not inside either.
      const auto is_inside
        = setting.value >= setting.smallest && setting.value <= setting.largest;
      if (!is_inside) {
        return setting.name;
      }
    }
    return std::nullopt;
  }

} // namespace

auto FindInvalidSetting(const body::BodySettings& settings) noexcept
  -> std::optional<std::string_view>
{
  return FindOutside({
    { .name = "mass", .value = settings.mass_kg, .largest = kLargestAxisValue },
    {
      .name = "linear_damping",
      .value = settings.linear_damping,
      .largest = kLargestAxisValue,
    },
    {
      .name = "angular_damping",
      .value = settings.angular_damping,
      .largest = kLargestAxisValue,
    },
    {
      .name = "friction",
      .value = settings.friction,
      .largest = kLargestAxisValue,
    },
    {
      .name = "restitution",
      .value = settings.restitution,
      .largest = kLargestAxisValue,
    },
    {
      .name = "gravity_factor",
      .value = settings.gravity_factor,
      .smallest = -kLargestAxisValue,
      .largest = kLargestAxisValue,
    },
  });
}

auto FindInvalidSetting(const character::CharacterSettings& settings) noexcept
  -> std::optional<std::string_view>
{
  return FindOutside({
    { .name = "mass", .value = settings.mass_kg },
    {
      .name = "max_slope_angle",
      .value = settings.max_slope_angle_radians,
      .largest = std::numbers::pi_v<float> / 2.0F,
    },
    { .name = "step_height", .value = settings.step_height },
    { .name = "step_down_distance", .value = settings.step_down_distance },
    { .name = "max_strength", .value = settings.max_strength },
    { .name = "skin_width", .value = settings.character_padding },
    {
      .name = "predictive_contact_distance",
      .value = settings.predictive_contact_distance,
    },
    {
      .name = "penetration_recovery_speed",
      .value = settings.penetration_recovery_speed,
      .largest = 1.0F,
    },
    {
      .name = "hit_reduction_cos_max_angle",
      .value = settings.jolt.hit_reduction_cos_max_angle,
      .smallest = -1.0F,
      .largest = 1.0F,
    },
  });
}

auto FindInvalidSetting(
  const softbody::SoftBodyMaterialParams& settings) noexcept
  -> std::optional<std::string_view>
{
  return FindOutside({
    { .name = "stiffness", .value = settings.stiffness },
    {
      .name = "global_damping",
      .value = settings.damping,
      .largest = kLargestSoftBodyDamping,
    },
    { .name = "edge_compliance", .value = settings.edge_compliance },
    { .name = "shear_compliance", .value = settings.shear_compliance },
    { .name = "bend_compliance", .value = settings.bend_compliance },
    { .name = "volume_compliance", .value = settings.volume_compliance },
    { .name = "pressure_coefficient", .value = settings.pressure_coefficient },
    {
      .name = "tether_max_distance_multiplier",
      .value = settings.tether_max_distance_multiplier,
      .smallest = 1.0F,
    },
  });
}

auto FindInvalidSetting(const softbody::SoftBodyDesc& settings) noexcept
  -> std::optional<std::string_view>
{
  if (const auto material = FindInvalidSetting(settings.material_params);
    material.has_value()) {
    return material;
  }
  if (settings.solver_iteration_count == 0U) {
    return "solver_iteration_count";
  }
  const auto& scale = settings.settings_scale;
  return FindOutside({
    { .name = "scale", .value = scale.x, .smallest = kSmallestScale },
    { .name = "scale", .value = scale.y, .smallest = kSmallestScale },
    { .name = "scale", .value = scale.z, .smallest = kSmallestScale },
    { .name = "restitution", .value = settings.restitution },
    { .name = "friction", .value = settings.friction },
    { .name = "vertex_radius", .value = settings.vertex_radius },
    {
      .name = "gravity_factor",
      .value = settings.gravity_factor,
      .smallest = -kLargestFloat,
    },
  });
}

} // namespace oxygen::physics
