//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/Upload/UploadTicket.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex::sceneprep {
struct GeometryRef;
} // namespace oxygen::vortex::sceneprep

namespace oxygen::vortex::upload {
class StagingProvider;
class UploadCoordinator;
} // namespace oxygen::vortex::upload

namespace oxygen::content {
class IAssetLoader;
} // namespace oxygen::content

namespace oxygen::vortex::resources {

//! Keeps meshes on the GPU, once for all views and scenes.
/*!
 It is the only writer of `ResidentMeshes`. A mesh is one LOD of a geometry
 asset. Two assets are never one mesh, however equal they are.

 ### How a mesh gets there

 A mesh is sent in pieces, up to a limit for all meshes in each frame. So the
 memory that sending takes does not grow with the mesh. It can be drawn when all
 of its pieces are there.

 A mesh whose content cannot be drawn fails once, and stays failed until another
 mesh takes its place. One that could not be sent is tried again in the next
 frame.

 ### How long it stays

 A mesh leaves the GPU when the asset loader no longer has its asset and nobody
 holds the mesh. The loader never has what a script or a program has made, so
 there only the second part counts.
*/
class GeometryResidency {
public:
  struct Limits {
    static constexpr std::size_t kDefaultMaxUploadBytesPerFrame
      = 128ULL * 1024ULL * 1024ULL;

    std::size_t max_upload_bytes_per_frame { kDefaultMaxUploadBytesPerFrame };
    std::size_t max_completion_visits_per_frame { 128U };
    std::size_t max_eviction_visits_per_frame { 64U };
  };

  OXGN_VRTX_API GeometryResidency(observer_ptr<Graphics> gfx,
    observer_ptr<upload::UploadCoordinator> uploader,
    observer_ptr<upload::StagingProvider> provider,
    observer_ptr<content::IAssetLoader> asset_loader);

  OXGN_VRTX_API GeometryResidency(observer_ptr<Graphics> gfx,
    observer_ptr<upload::UploadCoordinator> uploader,
    observer_ptr<upload::StagingProvider> provider,
    observer_ptr<content::IAssetLoader> asset_loader, Limits limits);

  OXYGEN_MAKE_NON_COPYABLE(GeometryResidency)
  OXYGEN_MAKE_NON_MOVABLE(GeometryResidency)

  OXGN_VRTX_API ~GeometryResidency();

  //! Once in each frame, before anybody asks for a mesh.
  /*!
   Takes away what nobody needs any more, and shows what has arrived.
  */
  OXGN_VRTX_API auto OnFrameStart(RendererTag tag, frame::Slot slot) -> void;

  //! The handle of a mesh, which is on its way from the first time on.
  /*!
   The same for the same asset and LOD, as long as the mesh stays. When it is
   another mesh object than before, it takes the place of the old one.
  */
  OXGN_VRTX_API auto GetOrAllocate(const sceneprep::GeometryRef& geometry)
    -> sceneprep::GeometryHandle;

  //! Whether this mesh can be drawn now. To find out does not ask for it.
  OXGN_VRTX_NDAPI auto IsReady(const sceneprep::GeometryRef& geometry) const
    -> bool;

  //! Sends what waits, as far as the limit of the frame allows. It can be
  //! called again when more meshes were asked for.
  OXGN_VRTX_API auto EnsureFrameResources() -> void;

  OXGN_VRTX_NDAPI auto Meshes() const noexcept -> const ResidentMeshes&;

  OXGN_VRTX_NDAPI auto GetStats() const -> ResidencyStats;

  //! Of the pieces on their way.
  OXGN_VRTX_NDAPI auto GetPendingUploadCount() const -> std::size_t;
  OXGN_VRTX_NDAPI auto GetPendingUploadTickets() const
    -> std::vector<upload::UploadTicket>;

private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace oxygen::vortex::resources
