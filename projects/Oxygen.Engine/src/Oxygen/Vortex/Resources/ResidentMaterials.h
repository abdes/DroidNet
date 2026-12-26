//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//
#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/Types/MaterialRevision.h>
#include <Oxygen/Vortex/Types/MaterialShadingConstants.h>
#include <Oxygen/Vortex/Types/ProceduralGridMaterialConstants.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::resources {

//! What the GPU has of all materials: one row for each, at the index of its
//! handle.
/*!
 Everybody can read it. `MaterialResidency` is the only one that changes it, and
 gives it to others as a constant.
*/
class ResidentMaterials {
public:
  [[nodiscard]] auto Contains(
    const sceneprep::MaterialHandle handle) const noexcept -> bool
  {
    return handle.IsValid() && handle.get() < handles_.size()
      && handles_[handle.get()] == handle;
  }

  //! None when the material has left.
  OXGN_VRTX_NDAPI auto RevisionOf(
    sceneprep::MaterialHandle handle) const noexcept -> MaterialRevision;

  //! The highest number so far: another one says that some material has
  //! changed.
  [[nodiscard]] auto LatestRevision() const noexcept -> MaterialRevision
  {
    return latest_revision_;
  }

  //! The rows of all materials that are new or changed after `revision`.
  OXGN_VRTX_NDAPI auto ChangedSince(MaterialRevision revision) const
    -> std::vector<sceneprep::MaterialHandle::Index>;

  //! All rows. One that no material has is as a material without values.
  [[nodiscard]] auto ShadingConstants() const noexcept
    -> std::span<const MaterialShadingConstants>
  {
    return shading_;
  }

  //! The same rows, for a material that shows a grid.
  [[nodiscard]] auto GridConstants() const noexcept
    -> std::span<const ProceduralGridMaterialConstants>
  {
    return grids_;
  }

  auto Add(sceneprep::MaterialHandle handle,
    const MaterialShadingConstants& shading,
    const ProceduralGridMaterialConstants& grid) -> void;

  auto Remove(sceneprep::MaterialHandle handle) noexcept -> void;

  auto SetShading(sceneprep::MaterialHandle handle,
    const MaterialShadingConstants& shading) noexcept -> void;

private:
  auto Renew(std::size_t index) noexcept -> void;

  //! None in a free row.
  std::vector<sceneprep::MaterialHandle> handles_;
  std::vector<MaterialRevision> revisions_;
  std::vector<MaterialShadingConstants> shading_;
  std::vector<ProceduralGridMaterialConstants> grids_;
  MaterialRevision latest_revision_;
};

} // namespace oxygen::vortex::resources
