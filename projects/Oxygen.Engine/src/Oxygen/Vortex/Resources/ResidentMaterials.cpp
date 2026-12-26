//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//
#include <cstddef>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Vortex/Resources/ResidentMaterials.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/Types/MaterialRevision.h>
#include <Oxygen/Vortex/Types/MaterialShadingConstants.h>
#include <Oxygen/Vortex/Types/ProceduralGridMaterialConstants.h>

namespace oxygen::vortex::resources {

auto ResidentMaterials::RevisionOf(
  const sceneprep::MaterialHandle handle) const noexcept -> MaterialRevision
{
  return Contains(handle) ? revisions_[handle.get()] : MaterialRevision {};
}

auto ResidentMaterials::ChangedSince(const MaterialRevision revision) const
  -> std::vector<sceneprep::MaterialHandle::Index>
{
  auto changed = std::vector<sceneprep::MaterialHandle::Index> {};
  for (const auto handle : handles_) {
    if (handle.IsValid() && revisions_[handle.get()] > revision) {
      changed.push_back(handle.IndexValue());
    }
  }
  return changed;
}

auto ResidentMaterials::Add(const sceneprep::MaterialHandle handle,
  const MaterialShadingConstants& shading,
  const ProceduralGridMaterialConstants& grid) -> void
{
  DCHECK_F(handle.IsValid());
  const auto index = std::size_t { handle.get() };
  if (index >= handles_.size()) {
    revisions_.resize(index + 1U);
    shading_.resize(index + 1U);
    grids_.resize(index + 1U);
    // The last one, so that a failure before it changes nothing.
    handles_.resize(index + 1U);
  }
  handles_[index] = handle;
  shading_[index] = shading;
  grids_[index] = grid;
  Renew(index);
}

auto ResidentMaterials::Remove(const sceneprep::MaterialHandle handle) noexcept
  -> void
{
  DCHECK_F(Contains(handle));
  const auto index = std::size_t { handle.get() };
  handles_[index] = {};
  shading_[index] = {};
  grids_[index] = {};
  Renew(index);
}

auto ResidentMaterials::SetShading(const sceneprep::MaterialHandle handle,
  const MaterialShadingConstants& shading) noexcept -> void
{
  DCHECK_F(Contains(handle));
  shading_[handle.get()] = shading;
  Renew(handle.get());
}

auto ResidentMaterials::Renew(const std::size_t index) noexcept -> void
{
  latest_revision_ = MaterialRevision { latest_revision_.get() + 1U };
  revisions_[index] = latest_revision_;
}

} // namespace oxygen::vortex::resources
