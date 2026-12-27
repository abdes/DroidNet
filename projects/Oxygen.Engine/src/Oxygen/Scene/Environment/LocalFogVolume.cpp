//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>

#include <Oxygen/Data/Schema/Generated.SceneComponents.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>
#include <Oxygen/Scene/Internal/SettingsRules.h>

namespace oxygen::scene::environment {

namespace fog = data::schema::local_fog_volume;

/*!
 The cook checks a volume against the same ranges.
*/
auto ValidateSettings(const LocalFogVolumeSettings& settings)
  -> std::optional<EditError>
{
  return internal::CheckRules({
    {
      "radial_fog_extinction",
      settings.radial_fog_extinction,
      fog::kRadialFogExtinctionRange,
    },
    {
      "height_fog_extinction",
      settings.height_fog_extinction,
      fog::kHeightFogExtinctionRange,
    },
    {
      "height_fog_falloff",
      settings.height_fog_falloff,
      fog::kHeightFogFalloffRange,
    },
    {
      "height_fog_offset",
      settings.height_fog_offset,
      fog::kHeightFogOffsetRange,
    },
    { "fog_phase_g", settings.fog_phase_g, fog::kFogPhaseGRange },
    { "fog_albedo", settings.fog_albedo, fog::kFogAlbedoRRange },
    { "fog_emissive", settings.fog_emissive, fog::kFogEmissiveRRange },
    { "sort_priority", settings.sort_priority, fog::kSortPriorityRange },
  });
}

} // namespace oxygen::scene::environment
