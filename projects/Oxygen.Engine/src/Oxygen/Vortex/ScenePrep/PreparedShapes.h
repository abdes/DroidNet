//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <concepts>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <Oxygen/Base/NamedType.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/Types/MaterialRevision.h>
#include <Oxygen/Vortex/Types/MeshRevision.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::sceneprep {

//! The row that a draw has, and the material from which it was made.
struct PreparedDraw {
  DrawHandle row;
  MaterialHandle material;
  //! Of a material with holes: another one gives another shadow.
  MaterialRevision holes;
};

//! The draws of a shape at one LOD, and from what they were made.
struct PreparedLod {
  data::LodIndex lod;
  scene::LookRevision look;
  bool mirrored { false };
  GeometryHandle mesh;
  MeshRevision mesh_revision;
  //! They are no longer right. Those that are made in their place take over
  //! their rows.
  bool is_outdated { false };
  std::vector<PreparedDraw> draws;
};

//! The rows that a shape has, and from what they were made.
struct PreparedShape {
  scene::NodeHandle node;
  ShapeHandle row;
  scene::LookRevision look;
  //! None when the row could not be written, and has to be made again.
  std::optional<scene::PlaceRevision> place;
  scene::StartRevision start;
  //! Whether there was something of it to draw.
  bool shown { false };
  //! Whether its place turns it into its mirror image.
  bool mirrored { false };
  std::vector<PreparedLod> lods; //!< Only those that a view has shown.

  //! The draws at this LOD. Null when there are none, or none that are right.
  OXGN_VRTX_NDAPI auto DrawsAt(data::LodIndex lod) const -> const PreparedLod*;
};

//! Another one whenever something of any shape is different. Zero is none.
using PreparedRevision = NamedType<std::uint64_t, struct PreparedRevisionTag,
  Comparable, Printable, DefaultInitialized>;

//! What scene preparation knows of the shapes of one scene.
/*!
 It stays from frame to frame. A shape that nobody touched for a long time is
 still in there, and is found to be the same.
*/
class PreparedShapes {
public:
  //! Null when the node has no shape that was prepared.
  OXGN_VRTX_NDAPI auto Find(const scene::NodeHandle& node) const noexcept
    -> const PreparedShape*;

  //! Those of all nodes, at the index of the node. Some are of no node.
  [[nodiscard]] auto ByNodeIndex() const noexcept
    -> std::span<const PreparedShape>
  {
    return shapes_;
  }
  //! All nodes that have a shape.
  OXGN_VRTX_NDAPI auto Nodes() const -> std::vector<scene::NodeHandle>;

  //! \pre Its node has no shape.
  OXGN_VRTX_API auto Add(PreparedShape shape) -> void;
  OXGN_VRTX_API auto Remove(const scene::NodeHandle& node) -> void;
  //! The only way to change what is known of a shape, so that `NeedsDraws` and
  //! `Revision` always tell of it.
  /*!
   \pre The node has a shape that was prepared.
  */
  template <std::invocable<PreparedShape&> Edit>
  auto Change(const scene::NodeHandle& node, Edit&& edit) -> void
  {
    auto& shape = Get(node);
    std::invoke(std::forward<Edit>(edit), shape);
    OnChanged(shape);
  }

  //! Whether draws have to be made for a view that shows this LOD. Never for a
  //! hidden shape.
  /*!
   Each view asks this for all shapes in each frame. So the answers are kept in
   one array, and not looked up in the records.
  */
  [[nodiscard]] auto NeedsDraws(
    const ShapeIndex shape, const data::LodIndex lod) const -> bool
  {
    return (made_lods_.at(shape.get()) & (1U << lod.get())) == 0U;
  }
  //! The index of each shape is below this.
  [[nodiscard]] auto IndexCount() const noexcept -> std::uint32_t
  {
    return static_cast<std::uint32_t>(made_lods_.size());
  }

  [[nodiscard]] auto Revision() const noexcept -> PreparedRevision
  {
    return revision_;
  }

private:
  static constexpr auto kNeedsNothing = std::uint8_t { 0xFFU };

  OXGN_VRTX_NDAPI auto Get(const scene::NodeHandle& node) -> PreparedShape&;
  OXGN_VRTX_API auto OnChanged(const PreparedShape& shape) -> void;

  std::vector<PreparedShape> shapes_; //!< At the index of the node.
  //! At the `ShapeIndex`: a bit for each LOD that needs no draws.
  std::vector<std::uint8_t> made_lods_;
  PreparedRevision revision_ { 1U };
};

} // namespace oxygen::vortex::sceneprep
