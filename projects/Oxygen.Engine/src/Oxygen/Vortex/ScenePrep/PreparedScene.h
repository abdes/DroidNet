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
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/ScenePrep/ChangedRows.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/ScenePrep/LodInputs.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>
#include <Oxygen/Vortex/ScenePrep/SceneStages.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/ScenePrep/ShownLodsOnGpu.h>
#include <Oxygen/Vortex/ScenePrep/ViewDraws.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/MaterialRevision.h>
#include <Oxygen/Vortex/Types/MeshRevision.h>
#include <Oxygen/Vortex/Types/ShadowCaster.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
class ResolvedView;
} // namespace oxygen

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::vortex::resources {
class GeometryResidency;
class MaterialResidency;
} // namespace oxygen::vortex::resources

namespace oxygen::vortex::sceneprep {

//! Who has the meshes and materials that draws point to.
struct DrawContent {
  observer_ptr<resources::GeometryResidency> meshes;
  observer_ptr<resources::MaterialResidency> materials;
};

//! What a view draws that casts a shadow, and what it was found from.
struct ViewShadowCasters {
  std::shared_ptr<const std::vector<ShadowCaster>> all;
  PreparedRevision prepared;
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
 It has the data, and runs the stages over it. The stages decide, and are in
 `SceneStages.h` and `ViewStages.h`.

 ### In each frame in which the scene is drawn

 1. `Prepare`, once each time before its views are prepared. It finds what
    changed, and nothing when nothing did.
 2. `PrepareView`, for each view.
 3. `SendChanges`, when all views are prepared and none is drawn.

 When something fails in between, what was not sent counts as made from nothing,
 and the next `Prepare` finds it again.

 The scene does not say when it ends. It is not kept alive by this either.
*/
class PreparedScene {
public:
  OXGN_VRTX_API PreparedScene(observer_ptr<Graphics> gfx,
    std::weak_ptr<const scene::Scene> scene, const DrawContent& content);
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

  //! The run of scene preparation for a view of this scene.
  /*!
   \param keeps_state Whether the next picture of the view starts from this one.
   If not, each picture starts anew, and all is let go in the next frame.
   \pre The scene is there, and `Prepare` ran in this frame.
  */
  OXGN_VRTX_API auto PrepareView(
    ViewId view, bool keeps_state, const ResolvedView& camera) -> void;

  //! \pre The view was prepared.
  [[nodiscard]] auto View(const ViewId view) const -> const SceneView&
  {
    return views_.at(view);
  }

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
    return shapes_;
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

  //! The draws of a node at a LOD. None when it is hidden, or when they are not
  //! there.
  OXGN_VRTX_NDAPI auto DrawsOf(const scene::NodeHandle& node,
    data::LodIndex lod) const -> std::vector<DrawIndex>;

  //! What a view draws that casts a shadow, after `SendChanges`.
  /*!
   \return The same list as the last time, as long as nothing in it is
   different. Then it is not made again.
   \pre The view was prepared.
  */
  OXGN_VRTX_NDAPI auto ShadowCastersOf(ViewId view)
    -> std::shared_ptr<const std::vector<ShadowCaster>>;

  [[nodiscard]] auto Draws() const noexcept -> const DrawRows&
  {
    return draws_;
  }
  [[nodiscard]] auto Bins() const noexcept -> const DrawBins& { return bins_; }

  //! The view is gone.
  auto ForgetView(const ViewId view) -> void { views_.erase(view); }

  //! Of the rows of the shapes.
  OXGN_VRTX_NDAPI auto GetShapeStats() const -> resources::ResidencyStats;
  //! Of the rows of the draws, and of the bins.
  OXGN_VRTX_NDAPI auto GetDrawStats() const -> resources::ResidencyStats;

private:
  //! The numbers that the scene has for all of its shapes together.
  struct SceneRevisions {
    scene::LookRevision looks;
    scene::PlaceRevision places;
    scene::StartRevision starts;

    auto operator==(const SceneRevisions&) const -> bool = default;
  };

  //! The state of all meshes and materials together.
  struct ContentRevisions {
    MeshRevision meshes;
    MaterialRevision materials;

    auto operator==(const ContentRevisions&) const -> bool = default;
  };

  auto ForgetUnsent() -> void;
  auto StartView(ViewId view, bool keeps_state) -> SceneView&;
  //! One for each kind of row that changed. None when there is no memory.
  [[nodiscard]] auto MakeBatches(RowWritePass& row_write_pass)
    -> std::optional<std::vector<RowBatch>>;
  [[nodiscard]] auto FindOutdated(const scene::Scene& scene) -> OutdatedShapes;
  //! The shapes whose draws are perhaps no longer right.
  [[nodiscard]] auto FindShapesToCompare(const OutdatedShapes& outdated)
    -> std::vector<scene::NodeHandle>;

  observer_ptr<Graphics> gfx_;
  std::weak_ptr<const scene::Scene> scene_;
  DrawContent content_;

  PreparedShapes prepared_;
  ShapeRows shapes_;
  DrawRows draws_;
  DrawBins bins_;
  LodInputs lod_inputs_;
  std::unordered_map<ViewId, SceneView> views_;
  //! Those that keep nothing for the next frame.
  std::vector<ViewId> passing_views_;
  ChangedRows<ShapeIndex> changed_;
  //! None when the shapes have to be compared, whatever the scene says.
  std::optional<SceneRevisions> seen_;
  //! When the draws were compared with them last.
  ContentRevisions seen_content_;
  //! Those with draws that are not right, until these are let go.
  std::vector<scene::NodeHandle> outdated_draws_;
  std::optional<SceneFrame> frame_;

  std::vector<PlaceWrite> writes_; //!< What was not sent yet.
  bool sent_ { true }; //!< Whether all since the last `Prepare` was sent.
  std::uint64_t sent_shape_bytes_ { 0U };
  std::uint64_t sent_draw_bytes_ { 0U };
};

} // namespace oxygen::vortex::sceneprep
