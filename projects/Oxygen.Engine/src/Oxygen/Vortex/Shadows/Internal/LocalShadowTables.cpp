//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowMaps.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowTables.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Shadows/Types/LocalShadows.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

namespace oxygen::vortex::shadows::internal {

namespace {

  auto MakeReference(const LocalShadowEntry& entry, const LocalLightIndex light)
    -> LightShadowReference
  {
    const auto has_record = entry.projection != kShadowProjectionNone;
    return {
      .projection_kind = entry.projection,
      .record_index = has_record ? ShadowRecordIndex { light.get() }
                                 : kInvalidShadowRecordIndex,
      .selection_index = LightSelectionIndex { light.get() },
      .coverage_state = entry.coverage,
    };
  }

  auto MakeSpot(const LocalShadowEntry& entry, const LocalLight& light,
    const LocalLightIndex index) -> ProjectedLocalShadowRecord
  {
    auto record = PrepareSpotProjection(light, entry.resolution);
    record.surface_srv = entry.surface;
    record.array_layer = entry.first_layer;
    record.light_index = index;
    record.shadow_strength = entry.strength;
    return record;
  }

  auto MakePoint(const LocalShadowEntry& entry, const LocalLight& light,
    const LocalLightIndex index) -> CubeLocalShadowRecord
  {
    auto record = PreparePointProjection(light, entry.resolution);
    record.surface_srv = entry.surface;
    record.first_array_layer = entry.first_layer;
    record.light_index = index;
    record.shadow_strength = entry.strength;
    record.pcf_sample_count = entry.pcf_samples;
    return record;
  }

} // namespace

auto DescribeLocalShadows(const ShadowedLocalLights& shadowed,
  const ViewLocalShadows& view, const std::uint32_t point_pcf_samples)
  -> std::vector<LocalShadowEntry>
{
  auto entries = std::vector<LocalShadowEntry>(shadowed.lights.size());
  for (const auto light : shadowed.casting) {
    const auto& shadow = view.lights.at(light.get());
    auto& entry = entries.at(light.get());
    entry.coverage = shadow.coverage;
    if (shadow.coverage != kShadowCoverageComplete) {
      continue;
    }
    const auto& slot = *shadow.map->drawn->version->slot;
    const auto is_cube = slot.backing->cube;
    const auto side_count = is_cube ? kCubeLocalShadowFaceCount : 1U;
    entry.projection = is_cube ? kShadowProjectionLocalCube
                               : kShadowProjectionLocalProjected2D;
    entry.light_change = shadowed.changes.at(light.get());
    entry.resolution = shadow.map->resolution;
    entry.surface = slot.backing->srv;
    entry.first_layer = ShadowArrayLayer { slot.offset * side_count };
    entry.strength = shadow.strength;
    entry.pcf_samples = is_cube ? point_pcf_samples : 0U;
  }
  return entries;
}

auto DescribeRecords(const std::span<const LocalShadowEntry> entries,
  const ShadowedLocalLights& shadowed) -> LocalShadows
{
  auto shadows = LocalShadows {};
  for (auto i = 0U; i < entries.size(); ++i) {
    const auto index = LocalLightIndex { i };
    const auto& entry = entries[i];
    const auto& light = shadowed.lights.at(i);
    shadows.references.push_back(MakeReference(entry, index));
    if (entry.projection == kShadowProjectionLocalProjected2D) {
      shadows.spots.push_back(MakeSpot(entry, light, index));
    } else if (entry.projection == kShadowProjectionLocalCube) {
      shadows.points.push_back(MakePoint(entry, light, index));
    }
  }
  return shadows;
}

LocalShadowTables::LocalShadowTables(const observer_ptr<Graphics> gfx)
  : references_(gfx, "Vortex.LightShadowReferences")
  , spots_(gfx, "Vortex.SpotShadowRecords")
  , points_(gfx, "Vortex.PointShadowRecords")
{
}

LocalShadowTables::~LocalShadowTables() = default;

auto LocalShadowTables::Send(std::vector<LocalShadowEntry> entries,
  const ShadowedLocalLights& shadowed, RowWritePass& row_write_pass) -> bool
{
  auto references = std::vector<LocalLightIndex> {};
  auto spots = std::vector<LocalLightIndex> {};
  auto points = std::vector<LocalLightIndex> {};
  for (auto i = 0U; i < entries.size(); ++i) {
    const auto& entry = entries.at(i);
    const auto is_new = i >= sent_.size();
    if (!is_new && sent_.at(i) == entry) {
      continue;
    }
    const auto light = LocalLightIndex { i };
    if (is_new || sent_.at(i).coverage != entry.coverage
      || sent_.at(i).projection != entry.projection) {
      references.push_back(light);
    }
    if (entry.projection == kShadowProjectionLocalProjected2D) {
      spots.push_back(light);
    } else if (entry.projection == kShadowProjectionLocalCube) {
      points.push_back(light);
    }
  }

  auto batches = std::vector<RowBatch> {};
  const auto add_batch
    = [&](auto& buffer, const std::vector<LocalLightIndex>& lights,
        auto row_of) -> bool {
    if (lights.empty()) {
      return true;
    }
    const auto batch = row_write_pass.MakeBatch(buffer, lights, row_of);
    if (batch) {
      batches.push_back(*batch);
    }
    return batch.has_value();
  };
  const auto entry_of
    = [&](const LocalLightIndex light) -> const LocalShadowEntry& {
    return entries.at(light.get());
  };
  const auto light_of = [&](const LocalLightIndex light) -> const LocalLight& {
    return shadowed.lights.at(light.get());
  };
  const auto has_memory
    = add_batch(references_, references,
        [&](const LocalLightIndex light) -> LightShadowReference {
          return MakeReference(entry_of(light), light);
        })
    && add_batch(spots_, spots,
      [&](const LocalLightIndex light) -> ProjectedLocalShadowRecord {
        return MakeSpot(entry_of(light), light_of(light), light);
      })
    && add_batch(points_, points,
      [&](const LocalLightIndex light) -> CubeLocalShadowRecord {
        return MakePoint(entry_of(light), light_of(light), light);
      });
  if (!has_memory || !row_write_pass.Write(batches)) {
    return false;
  }
  sent_ = std::move(entries);
  return true;
}

} // namespace oxygen::vortex::shadows::internal
