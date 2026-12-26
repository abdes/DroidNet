//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <deque>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/Types/MeshRevision.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::resources {

//! What the GPU has of one LOD of a geometry.
struct ResidentMesh {
  enum class State : std::uint8_t {
    kComing, //!< It is not all on the GPU yet. It cannot be drawn.
    kReady,
    kFailed, //!< Its content cannot be drawn.
  };

  //! Valid only when it is ready.
  ShaderVisibleIndex vertices { kInvalidShaderVisibleIndex };
  //! The same, and never valid for a mesh without indices.
  ShaderVisibleIndex indices { kInvalidShaderVisibleIndex };
  MeshRevision revision;
  State state { State::kComing };
};

//! What the GPU has of all meshes.
/*!
 Everybody can read it. `GeometryResidency` is the only one that changes it, and
 gives it to others as a constant.
*/
class ResidentMeshes {
public:
  //! None when the mesh of `handle` has left. What it points to stays in its
  //! place as long as the mesh does.
  OXGN_VRTX_NDAPI auto Find(sceneprep::GeometryHandle handle) const noexcept
    -> observer_ptr<const ResidentMesh>;

  //! The highest number so far: another one says that some mesh has changed.
  [[nodiscard]] auto LatestRevision() const noexcept -> MeshRevision
  {
    return latest_revision_;
  }

  //! Makes a place for a mesh that is on its way.
  auto Add(sceneprep::GeometryHandle handle) -> void;

  auto Remove(sceneprep::GeometryHandle handle) noexcept -> void;

  //! Lets all see `mesh` at `handle`, with another revision.
  auto Set(sceneprep::GeometryHandle handle, ResidentMesh mesh) noexcept
    -> void;

private:
  struct Place {
    //! None when it is free.
    sceneprep::GeometryHandle handle;
    ResidentMesh mesh;
  };

  auto NextRevision() noexcept -> MeshRevision;

  std::deque<Place> places_;
  MeshRevision latest_revision_;
};

} // namespace oxygen::vortex::resources
