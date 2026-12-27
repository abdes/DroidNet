//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::sceneprep {

//! The LOD that one view shows of each shape of a scene.
/*!
 It belongs to the view and not to the scene, because two views can look at the
 same shape from near and from far. It stays from frame to frame: the next LOD
 follows from this one, so that a shape at the border between two does not
 flicker.
*/
class ShownLods {
public:
  //! The LOD that the view shows. The finest one for a shape that it has not
  //! shown yet.
  [[nodiscard]] auto At(const ShapeIndex shape) const -> data::LodIndex
  {
    return data::LodIndex { shown_.at(shape.get()) };
  }

  //! One for each shape, at its `ShapeIndex`.
  [[nodiscard]] auto All() const noexcept -> std::span<const std::uint8_t>
  {
    return shown_;
  }

  //! The LOD that it showed before the last `StartChoice`.
  [[nodiscard]] auto LastAt(const ShapeIndex shape) const -> data::LodIndex
  {
    return data::LodIndex { last_.at(shape.get()) };
  }

  //! Remembers what is shown now as the last LODs.
  /*!
   \return The LODs, to be written anew. They are still the last ones, and the
   finest one for a shape that is new.
  */
  OXGN_VRTX_NDAPI auto StartChoice(std::size_t shape_count)
    -> std::span<std::uint8_t>;
  //! Goes back to the last LOD of this shape.
  OXGN_VRTX_API auto KeepLast(ShapeIndex shape) -> void;

private:
  std::vector<std::uint8_t> shown_;
  std::vector<std::uint8_t> last_;
};

} // namespace oxygen::vortex::sceneprep
