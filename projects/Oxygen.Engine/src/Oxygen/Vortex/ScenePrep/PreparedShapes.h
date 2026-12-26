//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <span>
#include <vector>

#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::sceneprep {

//! The row that a shape has, and from what it was made.
struct PreparedShape {
  scene::NodeHandle node;
  ShapeHandle row;
  scene::LookRevision look;
  //! None when the row could not be written, and has to be made again.
  std::optional<scene::PlaceRevision> place;
  scene::StartRevision start;
  //! Whether there was something of it to draw.
  bool shown { false };
};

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

  //! Takes the place of what is known of its node.
  OXGN_VRTX_API auto Put(const PreparedShape& shape) -> void;
  OXGN_VRTX_API auto Remove(const scene::NodeHandle& node) -> void;
  //! From now on, the row of this shape counts as made from nothing.
  OXGN_VRTX_API auto ForgetPlace(const scene::NodeHandle& node) -> void;

private:
  std::vector<PreparedShape> shapes_; //!< At the index of the node.
};

} // namespace oxygen::vortex::sceneprep
