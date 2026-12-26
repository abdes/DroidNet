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
#include <Oxygen/Vortex/ScenePrep/ChangedRows.h>
#include <Oxygen/Vortex/ScenePrep/LodInputs.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::scene {
class Scene;
class SceneNodeImpl;
namespace detail {
  class RenderableComponent;
} // namespace detail
} // namespace oxygen::scene

//! The stages of scene preparation that run once for a scene, before its views.
namespace oxygen::vortex::sceneprep {

//! A shape that is not as it was when it was prepared, or that never was.
struct OutdatedShape {
  scene::NodeHandle handle;
  observer_ptr<const scene::SceneNodeImpl> node;
  observer_ptr<const scene::detail::RenderableComponent> shape;
};

struct OutdatedShapes {
  std::vector<OutdatedShape> different;
  std::vector<PreparedShape> gone;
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

//! When a scene is drawn.
struct SceneFrame {
  frame::SequenceNumber number;
  //! Whether it was drawn in the frame before too. If not, nothing in it has a
  //! motion.
  bool follows_last { false };
};

//! Brings the rows of the shapes up to date.
/*!
 It is the only writer of `ShapeRows` and of `ChangedRows`, for shapes.

 \param changed_last What changed when the scene was last drawn. Shapes that
 moved then, and not since, have stopped. Empty when this was found already.
 \param changed Gets the shapes that are new, different or gone.
 \return What the GPU has to write, each shape once.
*/
OXGN_VRTX_NDAPI auto TransformResolveStage(const SceneFrame& frame,
  const OutdatedShapes& outdated,
  std::span<const ChangedRow<ShapeIndex>> changed_last,
  PreparedShapes& prepared, ShapeRows& rows, ChangedRows<ShapeIndex>& changed)
  -> std::vector<PlaceWrite>;

//! Brings what the choice of LODs reads up to date.
/*!
 It is the only writer of `LodInputs`.

 \param prepared, rows As `TransformResolveStage` has left them.
*/
OXGN_VRTX_API auto UpdateLodInputs(const OutdatedShapes& outdated,
  const PreparedShapes& prepared, const ShapeRows& rows, LodInputs& lod_inputs)
  -> void;

} // namespace oxygen::vortex::sceneprep
