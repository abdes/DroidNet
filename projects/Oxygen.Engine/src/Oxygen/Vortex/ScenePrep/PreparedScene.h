//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/ScenePrep/ChangedRows.h>
#include <Oxygen/Vortex/ScenePrep/LodInputs.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>
#include <Oxygen/Vortex/ScenePrep/SceneDraws.h>
#include <Oxygen/Vortex/ScenePrep/SceneStages.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/ScenePrep/ShownLodsOnGpu.h>
#include <Oxygen/Vortex/ScenePrep/ViewDraws.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/ShadowCaster.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::vortex::sceneprep {

//! What a view draws that casts a shadow, and what it was found from.
struct ViewShadowCasters {
  std::shared_ptr<const std::vector<ShadowCaster>> all;
  DrawsRevision draws;
  std::vector<std::uint8_t> lods;
};

//! What one view keeps of a scene from frame to frame.
struct SceneView {
  explicit SceneView(const observer_ptr<Graphics> gfx)
    : lods_on_gpu(gfx)
    , draws(gfx)
  {
  }

  ShownLods lods;
  ShownLodsOnGpu lods_on_gpu;
  ViewDraws draws;
  ViewShadowCasters shadow_casters;
};

//! All that is kept of one scene from frame to frame, for all of its views.
/*!
 ### In each frame in which the scene is drawn

 1. `Prepare`, once each time before its views are prepared. It finds what
    changed, and nothing when nothing did.
 2. For each view, `StartView`, the choice of its LODs, and `PrepareDraws`.
 3. `SendChanges`, when all views are prepared and none is drawn.

 When something fails in between, what was not sent counts as made from nothing,
 and the next `Prepare` finds it again.

 The scene does not say when it ends. It is not kept alive by this either.
*/
class PreparedScene {
public:
  OXGN_VRTX_API PreparedScene(
    observer_ptr<Graphics> gfx, std::weak_ptr<const scene::Scene> scene);
  OXGN_VRTX_API ~PreparedScene();

  OXYGEN_MAKE_NON_COPYABLE(PreparedScene)
  OXYGEN_MAKE_NON_MOVABLE(PreparedScene)

  //! Once in each frame, when the GPU is done with the last one of this slot.
  OXGN_VRTX_API auto OnFrameStart(frame::Slot slot) -> void;

  //! Null when it has ended.
  [[nodiscard]] auto GetScene() const -> std::shared_ptr<const scene::Scene>
  {
    return scene_.lock();
  }

  //! The run of scene preparation for the scene itself.
  /*!
   \pre The scene is there, and was updated.
  */
  OXGN_VRTX_API auto Prepare(frame::SequenceNumber frame) -> void;

  //! What a view shows of this scene. The LODs are those of its last picture.
  /*!
   \param keeps_state Whether the next picture of the view starts from this one.
   If not, each picture starts anew, and all is let go in the next frame.
  */
  OXGN_VRTX_NDAPI auto StartView(ViewId view, bool keeps_state) -> SceneView&;

  //! \pre The view was started.
  [[nodiscard]] auto View(const ViewId view) const -> const SceneView&
  {
    return views_.at(view);
  }

  //! Makes the draws that the view shows and that are not there yet, and puts
  //! those that are transparent in order.
  /*!
   \pre The LODs of the view are chosen, and the scene is there.
  */
  OXGN_VRTX_API auto PrepareDraws(SceneView& view, const ViewDepth& depth,
    const DrawContent& content) -> void;

  //! Sends what changed since the last time, and nothing else: places, draws,
  //! bins, and the LODs and lists of the views.
  /*!
   \return False when they could not be sent. The scene must not be drawn then.
  */
  OXGN_VRTX_NDAPI auto SendChanges(RowWritePass& row_write_pass) -> bool;

  //! `kInvalidShapeIndex` when the node has no shape that was prepared.
  OXGN_VRTX_NDAPI auto FindShape(const scene::NodeHandle& node) const noexcept
    -> ShapeIndex;

  [[nodiscard]] auto Shapes() const noexcept -> const ShapeRows&
  {
    return rows_;
  }

  //! The shapes that are new, different or gone in this frame.
  [[nodiscard]] auto ChangedShapes() const noexcept
    -> const ChangedRows<ShapeIndex>&
  {
    return changed_;
  }

  //! The draws that a view shows of a node. None when it is hidden.
  OXGN_VRTX_NDAPI auto DrawsOf(const SceneView& view,
    const scene::NodeHandle& node) const -> std::vector<DrawIndex>;

  //! What a view draws that casts a shadow, after `SendChanges`.
  /*!
   \return The same list as the last time, as long as nothing in it is
   different. Then it is not made again.
   \pre The view was started.
  */
  OXGN_VRTX_NDAPI auto ShadowCastersOf(ViewId view)
    -> std::shared_ptr<const std::vector<ShadowCaster>>;

  //! What the views choose their LODs from.
  [[nodiscard]] auto GetLodInputs() const noexcept -> const LodInputs&
  {
    return lod_inputs_;
  }

  [[nodiscard]] auto Draws() const noexcept -> const SceneDraws&
  {
    return draws_;
  }

  //! The view is gone.
  auto ForgetView(const ViewId view) -> void { views_.erase(view); }

  //! Of the rows of the shapes.
  OXGN_VRTX_NDAPI auto GetStats() const -> resources::ResidencyStats;

private:
  //! The numbers that the scene has for all of its shapes together.
  struct SceneRevisions {
    scene::LookRevision looks;
    scene::PlaceRevision places;
    scene::StartRevision starts;

    auto operator==(const SceneRevisions&) const -> bool = default;
  };

  auto ForgetUnsent() -> void;
  //! One for each kind of row that changed. None when there is no memory.
  [[nodiscard]] auto MakeBatches(RowWritePass& row_write_pass)
    -> std::optional<std::vector<RowBatch>>;
  [[nodiscard]] auto FindOutdated(const scene::Scene& scene) -> OutdatedShapes;

  observer_ptr<Graphics> gfx_;
  std::weak_ptr<const scene::Scene> scene_;
  ShapeRows rows_;
  PreparedShapes shapes_;
  LodInputs lod_inputs_;
  SceneDraws draws_;
  std::unordered_map<ViewId, SceneView> views_;
  //! Those that keep nothing for the next frame.
  std::vector<ViewId> passing_views_;
  ChangedRows<ShapeIndex> changed_;
  //! None when the shapes have to be compared, whatever the scene says.
  std::optional<SceneRevisions> seen_;
  std::optional<SceneFrame> frame_;

  std::vector<PlaceWrite> writes_; //!< What was not sent yet.
  bool sent_ { true }; //!< Whether all since the last `Prepare` was sent.
  std::uint64_t sent_bytes_ { 0U };
};

} // namespace oxygen::vortex::sceneprep
