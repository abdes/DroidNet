//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <span>
#include <vector>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/ScenePrep/ChangedRows.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/ShadowCaster.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class ResolvedView;
} // namespace oxygen

namespace oxygen::data {
class Mesh;
} // namespace oxygen::data

namespace oxygen::scene {
class Scene;
class SceneNodeImpl;
namespace detail {
  class RenderableComponent;
} // namespace detail
} // namespace oxygen::scene

namespace oxygen::vortex::resources {
class GeometryResidency;
class MaterialResidency;
} // namespace oxygen::vortex::resources

//! The stages of scene preparation that run for each view, in this order.
/*!
 A stage reads what it gets as a constant, writes what it gets to write or
 returns it, and keeps nothing for itself.
*/
namespace oxygen::vortex::sceneprep {

class DrawBins;
class DrawRows;
class PreparedShapes;
class ShapeRows;
class ShownLods;
struct LodInputs;

//! From where a view looks at the shapes.
struct LodCamera {
  glm::vec3 position { 0.0F };
  //! In pixels. Zero when the view has no height.
  float focal_length { 0.0F };
};

//! Works out the LODs of all shapes anew, from those that are shown now.
OXGN_VRTX_API auto ChooseLods(
  const LodInputs& shapes, const LodCamera& camera, ShownLods& lods) -> void;

//! A shape whose draws have to be made at one LOD, with the mesh for them.
struct ResolvedMesh {
  scene::NodeHandle handle;
  observer_ptr<const scene::SceneNodeImpl> node;
  observer_ptr<const scene::detail::RenderableComponent> look;
  ShapeIndex shape { kInvalidShapeIndex };
  data::LodIndex lod;
  observer_ptr<const data::Mesh> mesh;
  GeometryHandle mesh_handle;
  resources::ResidentMesh on_gpu;
};

//! Finds the shapes that have no draws at the LOD that the view shows, and
//! their meshes.
/*!
 When the mesh of a LOD is not on the GPU yet, it is asked for together with its
 materials, and the view goes on with the last LOD, as long as it has something
 to show with it.

 \param lods Goes back to the last LOD of a shape that can only be shown with
 that one now.
 \return Those whose draws can be made now.
*/
OXGN_VRTX_NDAPI auto MeshResolver(const scene::Scene& scene,
  const PreparedShapes& prepared, const ShapeRows& shapes,
  resources::GeometryResidency& meshes, resources::MaterialResidency& materials,
  ShownLods& lods) -> std::vector<ResolvedMesh>;

//! The parts of a mesh that are not hidden.
OXGN_VRTX_NDAPI auto SubMeshVisibilityFilter(
  const scene::detail::RenderableComponent& look, data::LodIndex lod,
  const data::Mesh& mesh) -> std::vector<data::SubmeshIndex>;

//! Writes the rows of the draws of these parts, and puts them into their bins.
/*!
 A draw that was there already keeps its row. Those that were there, and are not
 made again, give theirs back.

 \param changed Gets the shape, since it looks different to a shadow now.
*/
OXGN_VRTX_API auto EmitPerVisibleSubmesh(const ResolvedMesh& mesh,
  std::span<const data::SubmeshIndex> parts, const ShapeRows& shapes,
  resources::MaterialResidency& materials, PreparedShapes& prepared,
  DrawRows& draws, DrawBins& bins, ChangedRows<ShapeIndex>& changed) -> void;

//! How deep something lies in the picture of a view.
class ViewDepth {
public:
  OXGN_VRTX_API explicit ViewDepth(const ResolvedView& view);

  //! Along the direction in which the view looks. With a perspective, what is
  //! large counts from its far end.
  OXGN_VRTX_NDAPI auto Of(const glm::vec4& sphere) const -> float;

private:
  //! Its product with a place is the depth of the place.
  glm::vec4 axis_;
  bool is_perspective_;
};

//! Puts the transparent draws in order that a view shows with these LODs.
/*!
 \return From far to near.
*/
OXGN_VRTX_NDAPI auto SortTransparent(const DrawBins& bins,
  const DrawRows& draws, const PreparedShapes& prepared,
  const ShapeRows& shapes, const ShownLods& lods, const ViewDepth& depth)
  -> std::vector<DrawIndex>;

//! What a view with these LODs draws that casts a shadow.
/*!
 \pre No draws are outdated, as after `ReleaseOutdatedDraws`.
*/
OXGN_VRTX_NDAPI auto FindShadowCasters(const PreparedShapes& prepared,
  const ShapeRows& shapes, const DrawRows& draws, const ShownLods& lods)
  -> std::vector<ShadowCaster>;

} // namespace oxygen::vortex::sceneprep
