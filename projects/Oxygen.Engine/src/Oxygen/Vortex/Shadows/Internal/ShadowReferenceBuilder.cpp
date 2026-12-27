//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <expected>
#include <limits>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

#include <glm/ext/vector_float3.hpp>

#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowEligibility.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowReferenceBuilder.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowFrameData.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightFlags.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

namespace oxygen::vortex::shadows::internal {
auto BuildShadowReferences(const FrameLightSelection& selection,
  const LocalLights& local_lights, ShadowFrameData& data,
  const ResolvedView* view) -> std::expected<void, LightingPreparationFailure>
{
  auto failure = LightingPreparationFailure {};
  constexpr auto kMaxCount = std::numeric_limits<std::uint32_t>::max();
  if (selection.directional_lights.size() > kMaxCount
    || local_lights.rows.size() > kMaxCount
    || data.directional_records.size() > kMaxCount
    || data.projected_local_records.size() > kMaxCount
    || data.cube_local_records.size() > kMaxCount) {
    failure.error = LightingPreparationError::kUnrepresentable;
    return std::unexpected(failure);
  }
  auto directional
    = std::vector<LightShadowReference>(selection.directional_lights.size());
  auto local = std::vector<LightShadowReference>(local_lights.rows.size());
  for (const auto& [index, light] :
    std::views::enumerate(selection.directional_lights)) {
    auto& reference = directional.at(index);
    reference.selection_index
      = LightSelectionIndex { static_cast<std::uint32_t>(index) };
    if ((light.shadow_flags & kDirectionalLightShadowFlagCastsShadows) != 0U) {
      reference.coverage_state = HasDirectionalShadowInfluence(light)
        ? kShadowCoverageComplete
        : kShadowCoverageNoInfluence;
    }
  }
  for (const auto index : local_lights.active) {
    const auto& light = local_lights.At(index);
    auto& reference = local.at(index.get());
    reference.selection_index = LightSelectionIndex { index.get() };
    if ((light.flags & kLocalLightFlagCastsShadows) != 0U) {
      reference.coverage_state = HasLocalShadowInfluence(light, view)
        ? kShadowCoverageComplete
        : kShadowCoverageNoInfluence;
    }
  }
  for (const auto index : data.local_quality_omissions) {
    if (index.get() >= local.size()
      || local[index.get()].coverage_state != kShadowCoverageComplete) {
      failure.light_index = index;
      return std::unexpected(failure);
    }
    local[index.get()].coverage_state = kShadowCoverageQualityOmitted;
  }
  //! The reference of a light whose shadow has no record yet. Null when the
  //! light has no shadow, has its record already, or is not there.
  const auto find_waiting
    = [](std::vector<LightShadowReference>& references,
        const std::uint32_t light) -> LightShadowReference* {
    if (light >= references.size()) {
      return nullptr;
    }
    auto& reference = references.at(light);
    return reference.coverage_state == kShadowCoverageComplete
        && reference.record_index == kInvalidShadowRecordIndex
      ? &reference
      : nullptr;
  };
  failure.family = LightingSelectionFamily::kDirectional;
  for (const auto& [index, record] :
    std::views::enumerate(data.directional_records)) {
    failure.selection_index = record.selection_index;
    const auto first = record.first_cascade.get();
    if (record.cascade_count == 0U || first > data.cascades.size()
      || record.cascade_count > data.cascades.size() - first) {
      return std::unexpected(failure);
    }
    for (std::uint32_t offset = 0U; offset < record.cascade_count; ++offset) {
      const auto& cascade = data.cascades.at(first + offset);
      if (!cascade.surface_srv.IsValid()
        || cascade.array_layer == kInvalidShadowArrayLayer) {
        return std::unexpected(failure);
      }
    }
    auto* const reference
      = find_waiting(directional, record.selection_index.get());
    if (reference == nullptr) {
      return std::unexpected(failure);
    }
    reference->projection_kind = kShadowProjectionCascaded2D;
    reference->record_index
      = ShadowRecordIndex { static_cast<std::uint32_t>(index) };
  }
  failure.family = LightingSelectionFamily::kLocal;
  for (const auto& [index, record] :
    std::views::enumerate(data.projected_local_records)) {
    failure.light_index = record.light_index;
    auto* const reference = find_waiting(local, record.light_index.get());
    if (reference == nullptr || !record.surface_srv.IsValid()
      || record.array_layer == kInvalidShadowArrayLayer) {
      return std::unexpected(failure);
    }
    reference->projection_kind = kShadowProjectionLocalProjected2D;
    reference->record_index
      = ShadowRecordIndex { static_cast<std::uint32_t>(index) };
  }
  for (const auto& [index, record] :
    std::views::enumerate(data.cube_local_records)) {
    failure.light_index = record.light_index;
    auto* const reference = find_waiting(local, record.light_index.get());
    if (reference == nullptr || !record.surface_srv.IsValid()
      || record.first_array_layer == kInvalidShadowArrayLayer) {
      return std::unexpected(failure);
    }
    reference->projection_kind = kShadowProjectionLocalCube;
    reference->record_index
      = ShadowRecordIndex { static_cast<std::uint32_t>(index) };
  }
  const auto find_incomplete
    = [](const std::vector<LightShadowReference>& references)
    -> std::optional<LightSelectionIndex> {
    const auto found = std::ranges::find_if(
      references, [](const LightShadowReference& reference) -> bool {
        return reference.coverage_state == kShadowCoverageComplete
          && reference.record_index == kInvalidShadowRecordIndex;
      });
    return found != references.end() ? std::optional { found->selection_index }
                                     : std::nullopt;
  };
  if (const auto missing = find_incomplete(directional)) {
    return std::unexpected(LightingPreparationFailure {
      .error = LightingPreparationError::kMissingShadow,
      .family = LightingSelectionFamily::kDirectional,
      .selection_index = *missing,
    });
  }
  if (const auto missing = find_incomplete(local)) {
    return std::unexpected(LightingPreparationFailure {
      .error = LightingPreparationError::kMissingShadow,
      .family = LightingSelectionFamily::kLocal,
      .light_index = LightIndex { missing->get() },
    });
  }
  data.directional_shadow_references = std::move(directional);
  data.local_shadow_references = std::move(local);
  return {};
}
} // namespace oxygen::vortex::shadows::internal
