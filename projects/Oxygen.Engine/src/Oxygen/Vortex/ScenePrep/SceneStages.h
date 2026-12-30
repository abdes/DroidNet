//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <span>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/ScenePrep/LodInputs.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/Types/ChangedShapes.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::scene {
class Scene;
class SceneNodeImpl;
namespace detail {
  class RenderableComponent;
} // namespace detail
} // namespace oxygen::scene

namespace oxygen::vortex::resources {
class ResidentMaterials;
class ResidentMeshes;
} // namespace oxygen::vortex::resources

//! The stages of scene preparation that run once for a scene. All but the last
//! one run before its views, in this order.
/*!
 A stage reads what it gets as a constant, writes what it gets to write or
 returns it, and keeps nothing for itself.
*/
namespace oxygen::vortex::sceneprep {

class DrawBins;
class DrawRows;

//! A shape that is not as it was when it was prepared, or that never was.
struct OutdatedShape {
  scene::NodeHandle handle;
  observer_ptr<const scene::SceneNodeImpl> node;
  observer_ptr<const scene::detail::RenderableComponent> shape;
};

//! A shape whose vertices are not where its mesh has them.
/*!
 It is told in each frame in which it is so, whatever moves them.
*/
struct DeformedShape {
  scene::NodeHandle node;
  //! How far they are from there at most, in the world.
  float swing { 0.0F };
  //! Whether they are somewhere else than in the last frame.
  bool moves { false };
};

struct OutdatedShapes {
  std::vector<OutdatedShape> different;
  //! Prepared before, and with other effects now. Perhaps also `different`.
  std::vector<OutdatedShape> with_other_effects;
  std::vector<PreparedShape> gone;
  //! Each once. Also those that are not deformed any more, without a swing.
  std::vector<DeformedShape> deformed;
  //! Whether there are shapes that wait for the next update of their scene.
  bool some_wait { false };
};

//! Finds the shapes of which something has to be made.
/*!
 It compares the revisions of all shapes with those from which they were
 prepared. A shape that was added or moved after the update of the scene has no
 place in the world yet, and waits for the next one.
*/
OXGN_VRTX_NDAPI auto ExtractionPreFilter(
  const scene::Scene& scene, const PreparedShapes& prepared) -> OutdatedShapes;

//! Adds those shapes that were deformed when the scene was last prepared, and
//! are not any more.
/*!
 \param deformed_last The nodes of those that were.
*/
OXGN_VRTX_NDAPI auto DeformationPreFilter(
  std::span<const DeformedShape> deformed,
  std::span<const scene::NodeHandle> deformed_last)
  -> std::vector<DeformedShape>;

//! When a scene is drawn.
struct SceneFrame {
  frame::SequenceNumber number;
  //! Whether it was drawn in the frame before too. If not, nothing in it has a
  //! motion.
  bool follows_last { false };
};

//! Brings the rows of the shapes up to date.
/*!
 It is the only writer of `ShapeRows`.

 \param changed_last What changed when the scene was last drawn. Shapes that
 moved then, and not since, have stopped. Empty when this was found already.
 \param changed Gets the shapes that are new, different or gone, and those that
 are deformed in another way.
 \return What the GPU has to write, each shape once.
*/
OXGN_VRTX_NDAPI auto TransformResolveStage(const SceneFrame& frame,
  const OutdatedShapes& outdated, std::span<const ChangedShape> changed_last,
  PreparedShapes& prepared, ShapeRows& rows, ChangedShapes& changed)
  -> std::vector<PlaceWrite>;

//! Brings what the choice of LODs reads up to date.
/*!
 It is the only writer of `LodInputs`.

 \param prepared, rows As `TransformResolveStage` has left them.
*/
OXGN_VRTX_API auto UpdateLodInputs(const OutdatedShapes& outdated,
  const PreparedShapes& prepared, const ShapeRows& rows, LodInputs& lod_inputs)
  -> void;

//! Gives the draws of shapes their other effects.
/*!
 Mostly, only the rows of the effects are written.

 \param changed Gets the shapes whose shadow is lighter or darker now.
 \return The shapes that have draws which are not right any more, since their
 own rows have to change too.
*/
OXGN_VRTX_NDAPI auto UpdateEffects(std::span<const OutdatedShape> shapes,
  const ShapeRows& rows, PreparedShapes& prepared, DrawRows& draws,
  ChangedShapes& changed) -> std::vector<scene::NodeHandle>;

//! Lets go the draws of shapes that are gone.
OXGN_VRTX_API auto ReleaseGoneDraws(
  std::span<const PreparedShape> gone, DrawRows& draws, DrawBins& bins) -> void;

//! Finds the draws that are no longer right, and hides those of hidden shapes.
/*!
 It compares the look of each shape, its mesh and its materials with those from
 which its draws were made.

 \param nodes The shapes to compare.
 \param changed Gets the shapes whose holes are others now, since they have
 another shadow.
 \return The shapes that have draws which are not right.
*/
OXGN_VRTX_NDAPI auto DrawsPreFilter(std::span<const scene::NodeHandle> nodes,
  const ShapeRows& shapes, const resources::ResidentMeshes& meshes,
  const resources::ResidentMaterials& materials, PreparedShapes& prepared,
  DrawBins& bins, ChangedShapes& changed) -> std::vector<scene::NodeHandle>;

//! After the last view: lets go the draws that are not right, and that no view
//! has shown since.
OXGN_VRTX_API auto ReleaseOutdatedDraws(
  std::span<const scene::NodeHandle> outdated, PreparedShapes& prepared,
  DrawRows& draws, DrawBins& bins) -> void;

} // namespace oxygen::vortex::sceneprep
