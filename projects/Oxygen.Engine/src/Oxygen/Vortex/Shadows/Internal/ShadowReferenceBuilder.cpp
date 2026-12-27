//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <expected>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowEligibility.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowReferenceBuilder.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowFrameData.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>

namespace oxygen::vortex::shadows::internal {

namespace {

  //! Whether all cascades of the light are there, each with a map.
  auto HasAllCascades(const DirectionalShadowRecord& record,
    const std::span<const ShadowCascadeBinding> cascades) -> bool
  {
    const auto first = record.first_cascade.get();
    return record.cascade_count != 0U && first <= cascades.size()
      && record.cascade_count <= cascades.size() - first
      && std::ranges::all_of(cascades.subspan(first, record.cascade_count),
        [](const ShadowCascadeBinding& cascade) -> bool {
          return cascade.surface_srv.IsValid()
            && cascade.array_layer != kInvalidShadowArrayLayer;
        });
  }

  auto IsWaiting(const LightShadowReference& reference) -> bool
  {
    return reference.coverage_state == kShadowCoverageComplete
      && reference.record_index == kInvalidShadowRecordIndex;
  }

} // namespace

auto BuildDirectionalShadowReferences(const FrameLightSelection& selection,
  ShadowFrameData& data) -> std::expected<void, LightingPreparationFailure>
{
  const auto fail = [](const LightSelectionIndex light) -> auto {
    return std::unexpected(LightingPreparationFailure {
      .error = LightingPreparationError::kMissingShadow,
      .family = LightingSelectionFamily::kDirectional,
      .selection_index = light,
    });
  };

  auto references
    = std::vector<LightShadowReference>(selection.directional_lights.size());
  for (const auto& [index, light] :
    std::views::enumerate(selection.directional_lights)) {
    auto& reference = references.at(index);
    reference.selection_index
      = LightSelectionIndex { static_cast<std::uint32_t>(index) };
    if ((light.shadow_flags & kDirectionalLightShadowFlagCastsShadows) != 0U) {
      reference.coverage_state = HasDirectionalShadowInfluence(light)
        ? kShadowCoverageComplete
        : kShadowCoverageNoInfluence;
    }
  }
  for (const auto& [index, record] :
    std::views::enumerate(data.directional_records)) {
    const auto light = record.selection_index;
    if (!HasAllCascades(record, data.cascades)
      || light.get() >= references.size()
      || !IsWaiting(references.at(light.get()))) {
      return fail(light);
    }
    auto& reference = references.at(light.get());
    reference.projection_kind = kShadowProjectionCascaded2D;
    reference.record_index
      = ShadowRecordIndex { static_cast<std::uint32_t>(index) };
  }
  if (const auto missing = std::ranges::find_if(references, IsWaiting);
    missing != references.end()) {
    return fail(missing->selection_index);
  }
  data.directional_shadow_references = std::move(references);
  return {};
}

} // namespace oxygen::vortex::shadows::internal
