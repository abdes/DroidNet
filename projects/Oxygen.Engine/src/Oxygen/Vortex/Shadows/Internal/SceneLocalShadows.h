//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowMaps.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowStages.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowTables.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/LocalShadowSettings.h>
#include <Oxygen/Vortex/Types/ChangedShapes.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::vortex {
class RowWritePass;
} // namespace oxygen::vortex

namespace oxygen::vortex::shadows::internal {

//! All that is kept of the shadow maps of the local lights of one scene from
//! frame to frame, for all of its views.
/*!
 It has the data, and runs the stages over it. The stages decide, and are in
 `LocalShadowStages.h`.

 ### In each frame in which the scene is drawn

 1. `Prepare`, once each time before its views are drawn. It finds which sides
    of the maps are outdated, and which map each view reads.
 2. `Draw`, for each view when it is drawn. A map that several views read is
    drawn for the first of them.

 The scene does not say when it ends. It is not kept alive by this either. While
 it is there and not drawn, its maps stay as they are.
*/
class SceneLocalShadows {
public:
  OXGN_VRTX_API SceneLocalShadows(
    observer_ptr<Graphics> gfx, std::weak_ptr<const scene::Scene> scene);
  OXGN_VRTX_API ~SceneLocalShadows();

  OXYGEN_MAKE_NON_COPYABLE(SceneLocalShadows)
  OXYGEN_MAKE_NON_MOVABLE(SceneLocalShadows)

  //! Whether the scene is still there.
  [[nodiscard]] auto HasScene() const noexcept -> bool
  {
    return !scene_.expired();
  }

  //! \param sides_left As in `ChooseMaps`.
  OXGN_VRTX_API auto Prepare(const SceneLocalShadowInputs& inputs,
    frame::SequenceNumber frame, const LocalShadowSettings& settings,
    std::uint32_t& sides_left) -> void;

  //! What a view needs to draw the shadow maps of its local lights.
  struct Drawer {
    observer_ptr<ConventionalShadowTargetAllocator> allocator;
    observer_ptr<ShadowSidesPass> sides_pass;
    observer_ptr<RowWritePass> row_write_pass;
    //! Of a point light, for each pixel.
    std::uint32_t point_pcf_samples { 0U };
    //! Whether new still maps can be made, and those that are there are used.
    bool has_still_maps { true };
  };

  //! Draws the outdated maps of a view, and sends which map each light has.
  /*!
   \pre The view was prepared.
   \throws std::runtime_error if something could not be sent. The view must not
   be drawn then, and the next frame tries again.
  */
  OXGN_VRTX_NDAPI auto Draw(const PreparedViewShadowInput& input,
    const Drawer& drawer) -> DrawnLocalShadows;

  [[nodiscard]] auto Shadowed() const noexcept -> const ShadowedLocalLights&
  {
    return shadowed_;
  }
  //! What is kept of a view. Null when it was not prepared.
  OXGN_VRTX_NDAPI auto FindView(ViewId view) const
    -> observer_ptr<const ViewLocalShadows>;
  //! Null when the view was not prepared.
  OXGN_VRTX_NDAPI auto FindTables(ViewId view) const
    -> observer_ptr<const LocalShadowTables>;
  //! Maps that the views keep. One that two views share counts for both.
  OXGN_VRTX_NDAPI auto MapUseCount() const -> std::size_t;

  //! The view is gone.
  auto ForgetView(const ViewId view) -> void { views_.erase(view); }
  //! Lets go of all maps when the scene is not drawn in this frame.
  /*!
   \return Whether there were any.
  */
  OXGN_VRTX_API auto MakeRoom(frame::SequenceNumber frame) -> bool;
  //! Lets go of all still maps. Their memory is there when the GPU is done with
  //! them.
  /*!
   \return Whether there were any.
  */
  OXGN_VRTX_API auto DropStillMaps() -> bool;

private:
  struct View {
    explicit View(const observer_ptr<Graphics> gfx)
      : tables(gfx)
    {
    }

    ViewLocalShadows shadows;
    LocalShadowTables tables;
    frame::SequenceNumber prepared;
  };

  auto StartFrame(frame::SequenceNumber frame) -> void;

  observer_ptr<Graphics> gfx_;
  std::weak_ptr<const scene::Scene> scene_;
  ShadowedLocalLights shadowed_;
  std::unordered_map<ViewId, View> views_;
  ChangeCount seen_shapes_; //!< The changes that were read.
  std::optional<frame::SequenceNumber> frame_;
};

} // namespace oxygen::vortex::shadows::internal
