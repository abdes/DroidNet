//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/Types/MeshRevision.h>

namespace oxygen::vortex::resources {

auto ResidentMeshes::Find(const sceneprep::GeometryHandle handle) const noexcept
  -> observer_ptr<const ResidentMesh>
{
  if (!handle.IsValid() || handle.get() >= places_.size()) {
    return {};
  }
  const auto& place = places_[handle.get()];
  return observer_ptr<const ResidentMesh> {
    place.handle == handle ? &place.mesh : nullptr,
  };
}

auto ResidentMeshes::Add(const sceneprep::GeometryHandle handle) -> void
{
  DCHECK_F(handle.IsValid());
  const auto index = std::size_t { handle.get() };
  if (index >= places_.size()) {
    places_.resize(index + 1U);
  }
  places_[index] = { .handle = handle, .mesh = {} };
}

auto ResidentMeshes::Remove(const sceneprep::GeometryHandle handle) noexcept
  -> void
{
  DCHECK_F(Find(handle) != nullptr);
  places_[handle.get()] = {};
  latest_revision_ = NextRevision();
}

auto ResidentMeshes::Set(
  const sceneprep::GeometryHandle handle, ResidentMesh mesh) noexcept -> void
{
  DCHECK_F(Find(handle) != nullptr);
  mesh.revision = NextRevision();
  latest_revision_ = mesh.revision;
  places_[handle.get()].mesh = mesh;
}

auto ResidentMeshes::NextRevision() noexcept -> MeshRevision
{
  return MeshRevision { latest_revision_.get() + 1U };
}

} // namespace oxygen::vortex::resources
