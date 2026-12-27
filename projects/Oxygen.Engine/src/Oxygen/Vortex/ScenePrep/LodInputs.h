//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/vec4.hpp>

#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::sceneprep {

//! What the choice of LODs reads of all shapes of a scene.
/*!
 It is the same for all views. There is one array for each number, so that the
 choice goes over all shapes at once. The index in all of them is `ShapeIndex`.
*/
struct LodInputs {
  static constexpr auto kBorderCount
    = std::size_t { data::pak::geometry::kMaxLodBoundaryCount };

  //! The middle of the shape in the world.
  std::vector<float> center_x;
  std::vector<float> center_y;
  std::vector<float> center_z;
  //! The borders of `scene::LodBorders`, in world units and squared.
  std::array<std::vector<float>, kBorderCount> coarser_beyond;
  std::array<std::vector<float>, kBorderCount> finer_within;
  //! 1 when the borders grow with the focal length of the view, else 0.
  std::vector<std::uint32_t> by_size;

  [[nodiscard]] auto ShapeCount() const noexcept -> std::size_t
  {
    return by_size.size();
  }

  //! The shape is new, or not as it was.
  /*!
   \param sphere Around the shape in the world. Its radius is the measure of the
   borders.
  */
  OXGN_VRTX_API auto Put(ShapeIndex shape, const glm::vec4& sphere,
    const scene::LodBorders& borders) -> void;

  //! The shape is gone. Whoever gets its index next starts at the finest LOD.
  OXGN_VRTX_API auto Remove(ShapeIndex shape) -> void;
};

} // namespace oxygen::vortex::sceneprep
