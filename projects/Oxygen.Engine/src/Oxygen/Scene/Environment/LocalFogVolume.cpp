//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Data/Schema/Generated.SceneComponents.h>
#include <Oxygen/Data/Schema/PropertyRange.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>

namespace oxygen::scene::environment {

namespace fog = data::schema::local_fog_volume;

/*!
 The cook checks a volume against the same ranges.
*/
auto ValidateSettings(const LocalFogVolumeSettings& settings)
  -> std::optional<EditError>
{
  const auto refuse = [](const char* field) -> EditError {
    return { .field = field, .message = "The value is out of its range" };
  };
  const auto holds = [](const data::schema::PropertyRange<float>& range,
                       const Vec3& rgb) -> bool {
    return range.Contains(rgb.x) && range.Contains(rgb.y)
      && range.Contains(rgb.z);
  };
  if (!fog::kRadialFogExtinctionRange.Contains(
        settings.radial_fog_extinction)) {
    return refuse("radial_fog_extinction");
  }
  if (!fog::kHeightFogExtinctionRange.Contains(
        settings.height_fog_extinction)) {
    return refuse("height_fog_extinction");
  }
  if (!fog::kHeightFogFalloffRange.Contains(settings.height_fog_falloff)) {
    return refuse("height_fog_falloff");
  }
  if (!fog::kHeightFogOffsetRange.Contains(settings.height_fog_offset)) {
    return refuse("height_fog_offset");
  }
  if (!fog::kFogPhaseGRange.Contains(settings.fog_phase_g)) {
    return refuse("fog_phase_g");
  }
  if (!holds(fog::kFogAlbedoRRange, settings.fog_albedo)) {
    return refuse("fog_albedo");
  }
  if (!holds(fog::kFogEmissiveRRange, settings.fog_emissive)) {
    return refuse("fog_emissive");
  }
  if (!fog::kSortPriorityRange.Contains(settings.sort_priority)) {
    return refuse("sort_priority");
  }
  return {};
}

} // namespace oxygen::scene::environment
