//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/vec4.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::vortex {
struct ViewOutline;
} // namespace oxygen::vortex

namespace oxygen::vortex::internal {

//! How an outline or a silhouette looks.
struct HighlightStyle {
  glm::vec4 color { 0.0F };
  float radius { 0.0F }; //!< Of an outline, in pixels.
  float hidden_alpha { 1.0F }; //!< Of its color, where the shape is hidden.

  auto operator==(const HighlightStyle&) const -> bool = default;
};

//! A node whose own geometry has a style.
struct HighlightedNode {
  scene::NodeHandle node;
  std::uint32_t style { 0U }; //!< Its index in `Highlights::styles`.

  auto operator==(const HighlightedNode&) const -> bool = default;
};

//! All that is drawn over the picture of one view for nodes.
struct Highlights {
  //! What a pixel of the mask can tell apart, besides nothing.
  static constexpr std::size_t kMaxStyles = 255U;

  //! Each once. Shapes with the same one get one line around all of them.
  std::vector<HighlightStyle> styles;
  std::vector<HighlightedNode> outlined;
  std::vector<HighlightedNode> silhouetted;
  //! Nodes that got nothing, since there are too many styles.
  std::size_t left_out { 0U };

  [[nodiscard]] auto IsEmpty() const noexcept -> bool
  {
    return outlined.empty() && silhouetted.empty();
  }
};

//! Finds the nodes that are highlighted, by the scene and by who shows it.
/*!
 In the scene, a node belongs to the nearest one above it that has an outline,
 itself included, and the same for a silhouette. Only nodes with a shape are
 named, each at most once in each list.

 \param of_view What the program of the view wants to have outlined. It wins
 over the scene. May be null.
*/
OXGN_VRTX_NDAPI auto CollectHighlights(const scene::Scene& scene,
  observer_ptr<const ViewOutline> of_view) -> Highlights;

} // namespace oxygen::vortex::internal
