
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <glm/vec3.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/NamedType.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Resources/DrawPasses.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/ScenePrep/ChangedRows.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>
#include <Oxygen/Vortex/ScenePrep/SceneStages.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/Types/MaterialRevision.h>
#include <Oxygen/Vortex/Types/MeshRevision.h>
#include <Oxygen/Vortex/Types/ShadowCaster.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::data {
class Mesh;
} // namespace oxygen::data

namespace oxygen::scene {
class Scene;
namespace detail {
  class RenderableComponent;
} // namespace detail
} // namespace oxygen::scene

namespace oxygen::vortex::resources {
class GeometryResidency;
class MaterialResidency;
} // namespace oxygen::vortex::resources

namespace oxygen::vortex::sceneprep {

class ShownLods;

//! Who has the meshes and materials that draws point to.
struct DrawContent {
  observer_ptr<resources::GeometryResidency> meshes;
  observer_ptr<resources::MaterialResidency> materials;
};

//! Says which state of the draws of a scene this is. It becomes another one
//! when a draw, or the place of its shape, does. Zero is none.
using DrawsRevision = NamedType<std::uint64_t, struct DrawsRevisionTag,
  Comparable, Printable, DefaultInitialized>;

//! The draws of one scene, for all of its views.
/*!
 A draw is made when a view shows a LOD that has none yet, and stays until its
 shape looks different or is gone. It has nothing of a camera in it.

 ### In each frame in which the scene is drawn

 1. `Update`, once each time before the views. It finds the draws that are no
    longer right.
 2. `MakeMissing`, for each view, when its LODs are chosen.
 3. `ReleaseOutdated`, after the last view. From then on, each draw is right.
 4. `AddBatches`, and `OnSent` when the GPU has them.
*/
class SceneDraws {
public:
  OXGN_VRTX_API explicit SceneDraws(observer_ptr<Graphics> gfx);
  OXGN_VRTX_API ~SceneDraws();

  OXYGEN_MAKE_NON_COPYABLE(SceneDraws)
  OXYGEN_MAKE_NON_MOVABLE(SceneDraws)

  //! Once in each frame, when the GPU is done with the last one of this slot.
  OXGN_VRTX_API auto OnFrameStart(frame::Slot slot) -> void;

  //! \param prepared As `TransformResolveStage` has left it.
  OXGN_VRTX_API auto Update(
    const OutdatedShapes& outdated, const PreparedShapes& prepared) -> void;

  //! Makes the draws of all shapes that have none at the LOD that they show.
  /*!
   A mesh that is not there is asked for, and its draws are made in a later run.

   \param lods Goes back to the last LOD of a shape that can only be shown with
   that one now.
   \param changed Gets the shapes that look different to a shadow now.
  */
  OXGN_VRTX_API auto MakeMissing(const scene::Scene& scene,
    const ShapeRows& shapes, ShownLods& lods, const DrawContent& content,
    ChangedRows<ShapeIndex>& changed) -> void;

  //! Lets go the draws that are not right, and that no view has shown since.
  OXGN_VRTX_API auto ReleaseOutdated() -> void;

  //! Whether the draws of a shape at this LOD are there, and right.
  [[nodiscard]] auto HasDraws(
    const ShapeIndex shape, const data::LodIndex lod) const -> bool
  {
    return (made_lods_.at(shape.get()) & (1U << lod.get())) != 0U;
  }

  //! The draws of a shape at a LOD. None when it is hidden, or when they are
  //! not there.
  OXGN_VRTX_NDAPI auto DrawsOf(ShapeIndex shape, data::LodIndex lod) const
    -> std::vector<DrawIndex>;

  //! What a view with these LODs draws that casts a shadow.
  /*!
   \pre All draws are right, as after `ReleaseOutdated`.
  */
  OXGN_VRTX_NDAPI auto ShadowCasters(const ShownLods& lods,
    const ShapeRows& shapes, const PreparedShapes& prepared) const
    -> std::vector<ShadowCaster>;

  [[nodiscard]] auto Revision() const noexcept -> DrawsRevision
  {
    return revision_;
  }
  [[nodiscard]] auto Rows() const noexcept -> const DrawRows& { return rows_; }
  [[nodiscard]] auto Bins() const noexcept -> const DrawBins& { return bins_; }

  //! Adds batches with all that the GPU does not have yet.
  /*!
   \return False when there is no memory for them. Nothing is lost then, and the
   next frame tries again.
  */
  OXGN_VRTX_NDAPI auto AddBatches(
    RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool;
  OXGN_VRTX_API auto OnSent() -> void;

  OXGN_VRTX_NDAPI auto GetStats() const -> resources::ResidencyStats;

private:
  struct MadeDraw {
    DrawHandle row;
    MaterialHandle material;
    //! Of a material with holes: another one gives another shadow.
    MaterialRevision holes;
  };

  //! The draws of a shape at one LOD, and from which mesh they were made.
  struct MadeLod {
    data::LodIndex lod;
    GeometryHandle mesh;
    MeshRevision mesh_revision;
    std::vector<MadeDraw> draws;
  };

  struct Shape {
    scene::LookRevision look;
    bool shown { false };
    bool mirrored { false };
    std::vector<MadeLod> lods; //!< Only those that a view has shown.
  };

  //! What all draws of a shape at a LOD have in common.
  struct MakeInput;

  //! No LOD of a hidden shape is missing.
  static constexpr auto kNothingMissing = std::uint8_t { 0xFFU };

  auto Renew() -> void;
  auto Forget(ShapeIndex shape, data::LodIndex lod) -> void;
  auto FindOutdated(const ShapeRows& shapes, const DrawContent& content,
    ChangedRows<ShapeIndex>& changed) -> void;
  auto Make(const MakeInput& input) -> void;

  // Stages of scene preparation, for a shape whose draws are missing.

  //! Finds the mesh that the view shows of the shape.
  auto MeshResolver(ShapeIndex shape, const scene::Scene& scene,
    const ShapeRows& shapes, ShownLods& lods, const DrawContent& content) const
    -> std::optional<MakeInput>;
  //! Writes the rows of a part, and puts them into their bins.
  auto EmitPerVisibleSubmesh(const MakeInput& input, data::SubmeshIndex submesh,
    std::vector<MadeDraw>& last, MadeLod& made) -> void;

  auto Release(const MadeLod& made) -> void;

  DrawRows rows_;
  DrawBins bins_;

  std::vector<Shape> shapes_; //!< At the `ShapeIndex`.
  //! At the `ShapeIndex`: a bit for each LOD whose draws are there, and right.
  std::vector<std::uint8_t> made_lods_;
  //! Those with LODs that have to be made again or released.
  std::vector<ShapeIndex> outdated_;
  DrawsRevision revision_ { 1U };
  //! Of all meshes and materials, when the draws were compared with them last.
  MeshRevision seen_meshes_;
  MaterialRevision seen_materials_;
  std::uint64_t sent_bytes_ { 0U };
};

} // namespace oxygen::vortex::sceneprep
